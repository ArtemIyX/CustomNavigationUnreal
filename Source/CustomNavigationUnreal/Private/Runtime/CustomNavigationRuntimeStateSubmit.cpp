// Created by Stalker7274

#include "Data/Struct/CustomNavigationPathSubmission.h"
#include "Data/Struct/CustomNavigationRegionBuildRequest.h"
#include "Data/Struct/CustomNavigationRegionUpdateRequest.h"
#include "Runtime/CustomNavigationBuildRequestValidator.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "Misc/ScopeLock.h"

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitRegion(const FCustomNavRegionBuildRequest& Request)
{
	FCustomNavSubmitResult Result;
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

	FCustomNavReleasedData Released;
	FCustomNavGeometryLeasePtr Geometry;
	const FScopeLock ScopeLock(&Lock);
	Result.Status = AdmitBuild(Request.Region.Key, Request.Geometry, GeometryBytes, Geometry);
	if (!Result.IsAccepted())
	{
		return Result;
	}
	FCustomNavRuntimeRegion& Region = PrepareRegion(Request, Released);
	Region.Request = Request.Region;
	Region.Grid = Grid;
	Region.Pending.DirtyTiles.Empty();
	Region.Pending.bIsReset = true;
	Result.Handle.Id = StartBuild(Region, Geometry, Released);
	return Result;
}

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitUpdate(const FCustomNavRegionUpdateRequest& Request)
{
	FCustomNavSubmitResult Result;
	Result.Status = ECustomNavSubmitStatus::InvalidInput;
	if (!FCustomNavBuildRequestValidator::ValidateUpdate(Request, Result.Diagnostics))
	{
		return Result;
	}
	const FByteCount GeometryBytes = FCustomNavGeometryLease::ComputeBytes(Request.Geometry);
	if (!CanEverHold(GeometryBytes, Result.Diagnostics))
	{
		return Result;
	}

	FCustomNavReleasedData Released;
	FCustomNavGeometryLeasePtr Geometry;
	const FScopeLock ScopeLock(&Lock);
	FCustomNavRuntimeRegion* const Region = Regions.Find(Request.Key);
	if (!bIsClosed && (Region == nullptr || Region->CoordinateFrame != Request.CoordinateFrame))
	{
		Result.Status = ECustomNavSubmitStatus::UnknownRegion;
		return Result;
	}
	Result.Status = AdmitBuild(Request.Key, Request.Geometry, GeometryBytes, Geometry);
	if (!Result.IsAccepted())
	{
		return Result;
	}
	for (const FBox& Bounds : Request.DirtyBounds)
	{
		Region->Pending.DirtyTiles.Append(Region->Grid.FindTilesOverlapping(Bounds));
	}
	const bool bIsUnchanged = Region->IsSettled() && Region->Pending.DirtyTiles.IsEmpty();
	Result.Handle.Id = bIsUnchanged ? CompleteUnchanged(*Region) : StartBuild(*Region, Geometry, Released);
	return Result;
}

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitPath(const FCustomNavPathSubmission& Submission)
{
	FCustomNavSubmitResult Result;
	if (!Submission.Request.IsValid() || !Paths.CanEverFit(Submission.Request))
	{
		Result.Status = ECustomNavSubmitStatus::InvalidInput;
		return Result;
	}
	const FScopeLock ScopeLock(&Lock);
	if (bIsClosed)
	{
		Result.Status = ECustomNavSubmitStatus::ShutDown;
		return Result;
	}
	const FCustomNavRuntimeRegion* const Region = Regions.Find(Submission.Request.Key);
	const bool bHasRegion = Region != nullptr && Region->CoordinateFrame == Submission.CoordinateFrame;
	const FRequestId Id = MakeRequestId();
	if (!Paths.TryAdd(Id, Submission.Request, bHasRegion ? Region->InstanceId : 0))
	{
		Result.Status = ECustomNavSubmitStatus::QueueFull;
		return Result;
	}
	Result.Status = ECustomNavSubmitStatus::Accepted;
	Result.Handle.Id = Id;
	return Result;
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

ECustomNavSubmitStatus FCustomNavRuntimeState::AdmitBuild(const FCustomNavRegionKey& Key,
	const TArray<FCustomNavGeometryChunkPtr>& Geometry, const FByteCount GeometryBytes,
	FCustomNavGeometryLeasePtr& OutLease)
{
	if (bIsClosed)
	{
		return ECustomNavSubmitStatus::ShutDown;
	}
	const bool bIsRegionLimitReached = Regions.Num() >= MaxRegions && !Regions.Contains(Key);
	if (Builds.IsFull() || bIsRegionLimitReached)
	{
		return ECustomNavSubmitStatus::QueueFull;
	}
	OutLease = FCustomNavGeometryLease::TryMake(Geometry, GeometryBytes, GeometryBudget);
	return OutLease.IsValid() ? ECustomNavSubmitStatus::Accepted : ECustomNavSubmitStatus::QueueFull;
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
	ResolveBuild(Region, ECustomNavBuildStatus::Superseded, FCustomNavDiagnostics());
	// A running bake of a tile the change does not touch stays useful for the new build.
	if (Region.Pending.bIsReset || Region.Pending.DirtyTiles.Contains(Region.RunningBake.Coord))
	{
		CancelBake(Region);
	}
	Released.Meshes.Add(MoveTemp(Region.Outcome.Mesh));
	Released.Geometry.Add(MoveTemp(Region.Geometry));
	Region.Outcome = FCustomNavBuildOutcome();
	Region.Geometry = Geometry;
	Region.Pending.bHasNewGeometry = true;
	Region.Revision = ++LastRevision;
	Region.BuildId = MakeRequestId();

	FCustomNavBuildRecord Record;
	Record.Key = Region.Request.Key;
	Record.RegionInstanceId = Region.InstanceId;
	Record.Revision = Region.Revision;
	Builds.Add(Region.BuildId, Record);
	BuildOrder.AddUnique(Region.Request.Key);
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
