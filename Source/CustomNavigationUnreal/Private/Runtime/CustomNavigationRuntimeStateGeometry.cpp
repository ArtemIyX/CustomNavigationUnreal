// Created by Stalker7274

#include "Data/Struct/CustomNavigationGeometryDecision.h"
#include "Data/Struct/CustomNavigationRuntimeConfig.h"
#include "Data/Struct/CustomNavigationTileGeometryRequest.h"
#include "Runtime/CustomNavigationBuildRequestValidator.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "Runtime/CustomNavigationTileLifecycle.h"
#include "Misc/ScopeLock.h"

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitTileGeometry(const FCustomNavTileGeometryRequest& Request)
{
	FCustomNavSubmitResult Result;
	if (IsClosed())
	{
		Result.Status = ECustomNavSubmitStatus::ShutDown;
		return Result;
	}
	Result.Status = ECustomNavSubmitStatus::InvalidInput;
	if (!FCustomNavBuildRequestValidator::ValidateGeometryRequest(Request, Result.Diagnostics))
	{
		return Result;
	}
	// Declared before the lock, so input the request did not take is freed after it.
	FCustomNavGeometryDecision Decision;
	if (TryAcceptGeometry(Request, false, Decision, Result))
	{
		return Result;
	}
	if (!PrepareContribution(Request, Decision.Contribution, Result.Diagnostics))
	{
		Result.Status = ECustomNavSubmitStatus::InvalidInput;
		return Result;
	}
	verify(TryAcceptGeometry(Request, true, Decision, Result));
	return Result;
}

bool FCustomNavRuntimeState::TryAcceptGeometry(const FCustomNavTileGeometryRequest& Request, const bool bIsPrepared,
	FCustomNavGeometryDecision& InOutDecision, FCustomNavSubmitResult& OutResult)
{
	FCustomNavReleasedData Released;
	const FScopeLock ScopeLock(&Lock);
	OutResult.Status = DecideGeometry(Request, InOutDecision, OutResult.Diagnostics);
	if (!OutResult.IsAccepted())
	{
		return true;
	}
	if (Request.Operation == ECustomNavTileGeometryOperation::SetGeometry)
	{
		if (!bIsPrepared)
		{
			return false;
		}
		if (!InOutDecision.Contribution.Geometry.IsValid())
		{
			OutResult.Status = ECustomNavSubmitStatus::QueueFull;
			return true;
		}
	}
	AcceptGeometry(Request, InOutDecision, OutResult, Released);
	return true;
}

bool FCustomNavRuntimeState::PrepareContribution(const FCustomNavTileGeometryRequest& Request,
	FCustomNavTileContribution& OutContribution, FCustomNavDiagnostics& Diagnostics) const
{
	const FByteCount ChunkBytes = FCustomNavGeometryLease::ComputeBytes(Request.Geometry);
	const FByteCount BoundsBytes = FCustomNavRuntimeConfig::EstimateAllocationBytes(
									   static_cast<SIZE_T>(Request.Geometry.Num()) * sizeof(FBox), alignof(FBox))
								 + sizeof(TArray<FBox>);
	if (ChunkBytes < 0 || ChunkBytes > MAX_int64 - BoundsBytes)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::SubmissionTooLarge, FCustomNavBuildRequestValidator::StageName,
			TEXT("The geometry and its bounds exceed the submission size limit"));
		return false;
	}
	const FByteCount GeometryBytes = ChunkBytes + BoundsBytes;
	if (!CanEverHold(GeometryBytes, Diagnostics))
	{
		return false;
	}
	// The bounds share the contribution's lease, including while its immutable map is held by a bake.
	OutContribution.Geometry = PrepareGeometry(Request.Geometry, GeometryBytes);
	return !OutContribution.Geometry.IsValid()
		|| FCustomNavBuildRequestValidator::MeasureGeometry(Request.Geometry, OutContribution, Diagnostics);
}

ECustomNavTileGeometryState FCustomNavRuntimeState::GetDeclaredState(const ECustomNavTileGeometryOperation Operation)
{
	switch (Operation)
	{
		case ECustomNavTileGeometryOperation::SetGeometry:
			return ECustomNavTileGeometryState::Available;
		case ECustomNavTileGeometryOperation::DeclareEmpty:
			return ECustomNavTileGeometryState::ExplicitlyEmpty;
		case ECustomNavTileGeometryOperation::Withdraw:
			return ECustomNavTileGeometryState::Missing;
	}
	checkNoEntry();
	return ECustomNavTileGeometryState::Missing;
}

ECustomNavSubmitStatus FCustomNavRuntimeState::DecideGeometry(const FCustomNavTileGeometryRequest& Request,
	FCustomNavGeometryDecision& OutDecision, FCustomNavDiagnostics& Diagnostics)
{
	if (IsClosed())
	{
		return ECustomNavSubmitStatus::ShutDown;
	}
	const FCustomNavRuntimeRegion* const Region = FindTileRegion(Request.Key);
	if (Region == nullptr || (OutDecision.GridRevision != 0 && OutDecision.GridRevision != Region->GridRevision))
	{
		return ECustomNavSubmitStatus::UnknownRegion;
	}
	OutDecision.GridRevision = Region->GridRevision;
	if (!FCustomNavTileLifecycle::IsAddressable(Request.Key, *Region, Diagnostics))
	{
		return ECustomNavSubmitStatus::InvalidInput;
	}
	const FCustomNavTileContribution& Current = Region->GeometryRegistry.Get(Request.Key.Coord);
	if (Current.Revision != Request.ExpectedInputRevision)
	{
		return ECustomNavSubmitStatus::StaleRevision;
	}
	OutDecision.Contribution.State = GetDeclaredState(Request.Operation);
	OutDecision.bIsChange = Request.Operation == ECustomNavTileGeometryOperation::SetGeometry
						 || Current.State != OutDecision.Contribution.State;
	// A withdrawal frees resources, so the retained meshes never hold it up.
	const bool bIsMeshRoomNeeded =
		OutDecision.bIsChange && Request.Operation != ECustomNavTileGeometryOperation::Withdraw;
	if (Builds.IsFull() || (bIsMeshRoomNeeded && !RetainedMeshes.HasRoom()))
	{
		return ECustomNavSubmitStatus::QueueFull;
	}
	return ECustomNavSubmitStatus::Accepted;
}

void FCustomNavRuntimeState::AcceptGeometry(const FCustomNavTileGeometryRequest& Request,
	FCustomNavGeometryDecision& InOutDecision, FCustomNavSubmitResult& OutResult, FCustomNavReleasedData& Released)
{
	FCustomNavRuntimeRegion* const Region = FindTileRegion(Request.Key);
	check(Region != nullptr);
	const FIntPoint& Coord = Request.Key.Coord;
	FCustomNavTileContribution& Contribution = InOutDecision.Contribution;
	Contribution.Revision =
		InOutDecision.bIsChange ? ++LastInputRevision : Region->GeometryRegistry.Get(Coord).Revision;
	const bool bIsAnyTileAffected = InOutDecision.bIsChange && ChangeGeometry(*Region, Coord, Contribution, Released);

	const FRequestId Id = AddGeometryRecord(*Region, Request.Key, Contribution.Revision);
	if (bIsAnyTileAffected)
	{
		Region->GeometryRequests.Add(Coord, Id);
	}
	else
	{
		const FRevision Published = Region->IsSettled() ? Region->Revision : UnpublishedRevision;
		Builds.Finish(Id, ECustomNavBuildStatus::Success, FCustomNavDiagnostics(), Published);
	}
	OutResult.Handle.Id = Id;
	OutResult.Revision = Region->Revision;
	OutResult.InputRevision = Contribution.Revision;
}

bool FCustomNavRuntimeState::ChangeGeometry(FCustomNavRuntimeRegion& Region, const FIntPoint& Coord,
	const FCustomNavTileContribution& Contribution, FCustomNavReleasedData& Released)
{
	FRequestId Superseded = FCustomNavRequestHandle::InvalidId;
	if (Region.GeometryRequests.RemoveAndCopyValue(Coord, Superseded))
	{
		Builds.Finish(Superseded, ECustomNavBuildStatus::Superseded, FCustomNavDiagnostics(), UnpublishedRevision);
	}
	const FBox OldBounds = Region.GeometryRegistry.Get(Coord).Bounds;
	Released.Contributions.Add(Region.GeometryRegistry.Set(Coord, Contribution));
	bool bIsAnyTileAffected = false;
	for (TPair<FIntPoint, FCustomNavTileSlot>& Pair : Region.TileSlots)
	{
		const bool bIsAffected =
			Pair.Value.Target.IsReadingRegistry()
			&& (FCustomNavGeometryRegistry::IsRequired(Region.Grid, Pair.Key, Coord)
				|| FCustomNavGeometryRegistry::IsReaching(Region.Grid, Pair.Key, OldBounds)
				|| FCustomNavGeometryRegistry::IsReaching(Region.Grid, Pair.Key, Contribution.Bounds));
		if (!bIsAffected)
		{
			continue;
		}
		Pair.Value.Target.InputRevision = Contribution.Revision;
		Pair.Value.Target.DesiredRevision = ++LastTileRevision;
		if (IsMissingOtherInput(Region, Pair.Key, Coord))
		{
			continue;
		}
		StageTile(Region, Pair.Key, Released);
		bIsAnyTileAffected = true;
	}
	if (bIsAnyTileAffected)
	{
		RestartTileBuild(Region, Released);
	}
	return bIsAnyTileAffected;
}

bool FCustomNavRuntimeState::IsMissingOtherInput(
	const FCustomNavRuntimeRegion& Region, const FIntPoint& TileCoord, const FIntPoint& Coord)
{
	const TArray<FIntPoint> MissingInput = FindMissingInput(Region, TileCoord);
	const int32 NumOwn = MissingInput.Contains(Coord) ? 1 : 0;
	return MissingInput.Num() > NumOwn;
}

FCustomNavRuntimeState::FRequestId FCustomNavRuntimeState::AddGeometryRecord(
	const FCustomNavRuntimeRegion& Region, const FCustomNavTileKey& Key, const FRevision InputRevision)
{
	const FRequestId Id = MakeRequestId();
	FCustomNavBuildRecord Record;
	Record.Key = Region.Request.Key;
	Record.RegionInstanceId = Region.InstanceId;
	Record.Revision = Region.Revision;
	Record.Tile = Key;
	Record.InputRevision = InputRevision;
	Record.bIsTile = true;
	Record.bIsGeometry = true;
	Builds.Add(Id, Record);
	return Id;
}

void FCustomNavRuntimeState::CancelGeometry(const FCustomNavBuildRecord& Record, const FRequestId Id)
{
	FCustomNavRuntimeRegion* const Region = FindInstance(Record.Key, Record.RegionInstanceId);
	check(Region != nullptr);
	const int32 NumRemoved = Region->GeometryRequests.Remove(Record.Tile.Coord);
	check(NumRemoved == 1);
	Builds.Finish(Id, ECustomNavBuildStatus::Cancelled, FCustomNavDiagnostics(), UnpublishedRevision);
}
