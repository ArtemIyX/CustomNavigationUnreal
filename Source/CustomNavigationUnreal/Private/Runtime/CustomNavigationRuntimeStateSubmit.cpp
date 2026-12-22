// Created by Stalker7274

#include "Data/Struct/CustomNavigationRegionBuildRequest.h"
#include "Data/Struct/CustomNavigationRegionUpdateRequest.h"
#include "Runtime/CustomNavigationBuildRequestValidator.h"
#include "Runtime/CustomNavigationRuntimeProbe.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "Misc/ScopeLock.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitRegion(const FCustomNavRegionBuildRequest& Request)
{
	FCustomNavSubmitResult Result;
	if (IsClosed())
	{
		Result.Status = ECustomNavSubmitStatus::ShutDown;
		return Result;
	}
	Result.Status = ECustomNavSubmitStatus::InvalidInput;
	FCustomNavTileGrid Grid;
	if (!FCustomNavBuildRequestValidator::ValidateRegion(Request, Grid, Result.Diagnostics))
	{
		return Result;
	}
	const FByteCount GeometryBytes = FCustomNavGeometryLease::ComputeBytes(Request.Geometry);
	if (!CanEverHold(GeometryBytes, Result.Diagnostics))
	{
		return Result;
	}

	{
		const FScopeLock ScopeLock(&Lock);
		Result.Status = CheckBuildAdmission(Request.Region.Key);
		if (!Result.IsAccepted())
		{
			return Result;
		}
	}
	const FCustomNavGeometryLeasePtr Geometry = PrepareGeometry(Request.Geometry, GeometryBytes);
	FCustomNavReleasedData Released;
	const FScopeLock ScopeLock(&Lock);
	Result.Status = CheckBuildAdmission(Request.Region.Key);
	if (!Result.IsAccepted())
	{
		return Result;
	}
	if (!Geometry.IsValid())
	{
		Result.Status = ECustomNavSubmitStatus::QueueFull;
		return Result;
	}
	FCustomNavRuntimeRegion& Region = PrepareRegion(Request, Released);
	// Ends the requests of the old mode before its tiles go.
	ResolveBuild(Region, ECustomNavBuildStatus::Superseded, FCustomNavDiagnostics(), Released);
	ReleaseTiles(Region, Released);
	if (Region.Mode == ECustomNavRegionMode::Streaming || Request.Mode == ECustomNavRegionMode::Streaming)
	{
		RenewBuild(Region, Released);
	}
	Region.Mode = Request.Mode;
	Region.Request = Request.Region;
	Region.Grid = Grid;
	ResetResidency(Region, Released);
	Region.Residency.Mode = Request.Residency;
	Region.Pending.DirtyTiles.Empty();
	Region.Pending.LoadedTiles.Empty();
	Region.Pending.UnloadedTiles.Empty();
	Region.Pending.bIsReset = true;
	Result.Handle.Id = Request.Mode == ECustomNavRegionMode::Streaming ? StartStreaming(Region, Released)
																	   : StartBuild(Region, Geometry, Released);
	// Region submission handles are unique even across runtime instances.
	Region.GridRevision = Result.Handle.Id;
	Result.GridRevision = Region.GridRevision;
	Result.Revision = Region.Revision;
	return Result;
}

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitUpdate(const FCustomNavRegionUpdateRequest& Request)
{
	FCustomNavSubmitResult Result;
	if (IsClosed())
	{
		Result.Status = ECustomNavSubmitStatus::ShutDown;
		return Result;
	}
	Result.Status = ECustomNavSubmitStatus::InvalidInput;
	if (!FCustomNavBuildRequestValidator::ValidateUpdate(Request, Result.Diagnostics))
	{
		return Result;
	}
	FCustomNavTileGrid Grid;
	FRevision GridRevision = 0;
	FRevision Revision = 0;
	Result.Status = CaptureUpdateGrid(Request, Grid, GridRevision, Revision, Result.Diagnostics);
	if (!Result.IsAccepted())
	{
		return Result;
	}

#if WITH_DEV_AUTOMATION_TESTS
	if (ProbeForTesting.IsValid())
	{
		ProbeForTesting->OnUpdateGridCaptured();
	}
#endif
	const TSet<FIntPoint> DirtyTiles = FindDirtyTiles(Grid, Request.DirtyBounds);
	FCustomNavGeometryLeasePtr Geometry;
	bool bIsPrepared = false;
	for (;;)
	{
		FCustomNavReleasedData Released;
		{
			const FScopeLock ScopeLock(&Lock);
			Result.Status = CheckBuildAdmission(Request.Key);
			if (Result.Status == ECustomNavSubmitStatus::ShutDown)
			{
				return Result;
			}
			FCustomNavRuntimeRegion* const Region = FindUpdateRegion(Request);
			if (Region == nullptr || Region->GridRevision != GridRevision)
			{
				Result.Status = ECustomNavSubmitStatus::UnknownRegion;
				return Result;
			}
			if (Region->Revision != Revision)
			{
				Result.Status = ECustomNavSubmitStatus::StaleRevision;
				return Result;
			}
			if (!Result.IsAccepted())
			{
				return Result;
			}
			if (Region->IsSettled() && Region->Pending.DirtyTiles.IsEmpty() && DirtyTiles.IsEmpty())
			{
				Result.Handle.Id = CompleteUnchanged(*Region);
				Result.Revision = Region->Revision;
				return Result;
			}
			if (bIsPrepared)
			{
				if (!Geometry.IsValid())
				{
					Result.Status = ECustomNavSubmitStatus::QueueFull;
					return Result;
				}
				Region->Pending.DirtyTiles.Append(DirtyTiles);
				Result.Handle.Id = StartBuild(*Region, Geometry, Released);
				Result.Revision = Region->Revision;
				return Result;
			}
		}

		const FByteCount GeometryBytes = FCustomNavGeometryLease::ComputeBytes(Request.Geometry);
		if (!CanEverHold(GeometryBytes, Result.Diagnostics))
		{
			Result.Status = ECustomNavSubmitStatus::InvalidInput;
			return Result;
		}
		Geometry = PrepareGeometry(Request.Geometry, GeometryBytes);
		bIsPrepared = true;
	}
}

bool FCustomNavRuntimeState::IsClosed() const
{
	return bIsClosed.load(std::memory_order_relaxed);
}

ECustomNavSubmitStatus FCustomNavRuntimeState::CaptureUpdateGrid(const FCustomNavRegionUpdateRequest& Request,
	FCustomNavTileGrid& OutGrid, FRevision& OutGridRevision, FRevision& OutRevision, FCustomNavDiagnostics& Diagnostics)
{
	const FScopeLock ScopeLock(&Lock);
	if (IsClosed())
	{
		return ECustomNavSubmitStatus::ShutDown;
	}
	const FCustomNavRuntimeRegion* const Region = FindUpdateRegion(Request);
	if (Region == nullptr)
	{
		return ECustomNavSubmitStatus::UnknownRegion;
	}
	if (Region->Mode == ECustomNavRegionMode::Streaming)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileRequest, FCustomNavBuildRequestValidator::StageName,
			TEXT("A streaming region changes with tile requests, not with updates"));
		return ECustomNavSubmitStatus::InvalidInput;
	}
	if (Region->Residency.Mode != ECustomNavTileResidency::AllTiles)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, FCustomNavBuildRequestValidator::StageName,
			TEXT("The region is caller-driven: change its geometry with SubmitTileResidency"));
		return ECustomNavSubmitStatus::InvalidInput;
	}
	if (Request.ExpectedRevision.IsSet() && Request.ExpectedRevision.GetValue() != Region->Revision)
	{
		return ECustomNavSubmitStatus::StaleRevision;
	}
	OutGrid = Region->Grid;
	OutGridRevision = Region->GridRevision;
	OutRevision = Region->Revision;
	return ECustomNavSubmitStatus::Accepted;
}

FCustomNavGeometryLeasePtr FCustomNavRuntimeState::PrepareGeometry(
	const TArray<FCustomNavGeometryChunkPtr>& Chunks, const FByteCount Bytes) const
{
	const FCustomNavGeometryLeasePtr Geometry = FCustomNavGeometryLease::TryMake(Chunks, Bytes, GeometryBudget);
#if WITH_DEV_AUTOMATION_TESTS
	if (Geometry.IsValid() && ProbeForTesting.IsValid())
	{
		ProbeForTesting->OnGeometryPrepared();
	}
#endif
	return Geometry;
}

TSet<FIntPoint> FCustomNavRuntimeState::FindDirtyTiles(const FCustomNavTileGrid& Grid, const TArray<FBox>& DirtyBounds)
{
	TSet<FIntPoint> DirtyTiles;
	DirtyTiles.Reserve(Grid.NumTiles());
	TArray<FIntPoint> AffectedTiles;
	for (const FBox& Bounds : DirtyBounds)
	{
		Grid.FindTilesWithClippedGeometry(Bounds, AffectedTiles);
		DirtyTiles.Append(AffectedTiles);
		if (DirtyTiles.Num() == Grid.NumTiles())
		{
			break;
		}
	}
	return DirtyTiles;
}

FCustomNavRuntimeRegion* FCustomNavRuntimeState::FindUpdateRegion(const FCustomNavRegionUpdateRequest& Request)
{
	FCustomNavRuntimeRegion* const Region = Regions.Find(Request.Key);
	return Region != nullptr && Region->CoordinateFrame == Request.CoordinateFrame ? Region : nullptr;
}

bool FCustomNavRuntimeState::CanEverHold(const FByteCount GeometryBytes, FCustomNavDiagnostics& Diagnostics) const
{
	if (GeometryBudget->CanEverFit(GeometryBytes))
	{
		return true;
	}
	Diagnostics.Error(ECustomNavDiagnosticCode::SubmissionTooLarge, FCustomNavBuildRequestValidator::StageName,
		FString::Printf(TEXT("The geometry needs %lld bytes, more than MaxGeometryBytes"), GeometryBytes));
	return false;
}

ECustomNavSubmitStatus FCustomNavRuntimeState::CheckBuildAdmission(const FCustomNavRegionKey& Key)
{
	if (IsClosed())
	{
		return ECustomNavSubmitStatus::ShutDown;
	}
	const bool bIsRegionLimitReached = Regions.Num() >= MaxRegions && !Regions.Contains(Key);
	if (Builds.IsFull() || bIsRegionLimitReached || !RetainedMeshes.HasRoom())
	{
		return ECustomNavSubmitStatus::QueueFull;
	}
	return ECustomNavSubmitStatus::Accepted;
}

FCustomNavRuntimeRegion& FCustomNavRuntimeState::PrepareRegion(
	const FCustomNavRegionBuildRequest& Request, FCustomNavReleasedData& Released)
{
	const FCustomNavRegionKey& Key = Request.Region.Key;
	FCustomNavRuntimeRegion* const Existing = Regions.Find(Key);
	if (Existing != nullptr && Existing->CoordinateFrame == Request.CoordinateFrame)
	{
		return *Existing;
	}
	if (Existing != nullptr)
	{
		DetachRegion(Key, ECustomNavBuildStatus::Superseded, Released);
	}
	FCustomNavRuntimeRegion& Region = Regions.Add(Key);
	Region.InstanceId = ++LastInstanceId;
	Region.CoordinateFrame = Request.CoordinateFrame;
	Region.Build = MakeShared<FCustomNavRegionBuild, ESPMode::ThreadSafe>();
	return Region;
}

FCustomNavRuntimeState::FRequestId FCustomNavRuntimeState::StartBuild(
	FCustomNavRuntimeRegion& Region, const FCustomNavGeometryLeasePtr& Geometry, FCustomNavReleasedData& Released)
{

	// A running bake of a tile the change does not touch stays useful for the new build.
	if (Region.Pending.bIsReset || Region.Pending.DirtyTiles.Contains(Region.RunningBake.Coord))
	{
		CancelBake(Region);
	}
	Released.Geometry.Add(MoveTemp(Region.Geometry));
	Region.Geometry = Geometry;
	Region.Pending.bHasNewGeometry = true;
	return ReplaceBuild(Region, ++LastRevision, Released);
}

FCustomNavRuntimeState::FRequestId FCustomNavRuntimeState::ReplaceBuild(
	FCustomNavRuntimeRegion& Region, const FRevision Revision, FCustomNavReleasedData& Released)
{
	ResolveBuild(Region, ECustomNavBuildStatus::Superseded, FCustomNavDiagnostics(), Released);
	CancelPreparation(Region);
	RetireMesh(Region, Released);
	Region.Outcome = FCustomNavBuildOutcome();
	Region.Revision = Revision;
	Region.BuildId = MakeRequestId();

	FCustomNavBuildRecord Record;
	Record.Key = Region.Request.Key;
	Record.RegionInstanceId = Region.InstanceId;
	Record.Revision = Region.Revision;
	Builds.Add(Region.BuildId, Record);
	BuildOrder.RemoveSingle(Region.Request.Key);
	BuildOrder.Add(Region.Request.Key);
	return Region.BuildId;
}

FCustomNavRuntimeState::FRequestId FCustomNavRuntimeState::CompleteUnchanged(const FCustomNavRuntimeRegion& Region)
{
	const FRequestId Id = MakeRequestId();
	FCustomNavBuildRecord Record;
	Record.Key = Region.Request.Key;
	Record.RegionInstanceId = Region.InstanceId;
	Record.Revision = Region.Revision;
	Builds.Add(Id, Record);
	Builds.Finish(Id, Region.Outcome.Status, FCustomNavDiagnostics());
	return Id;
}
