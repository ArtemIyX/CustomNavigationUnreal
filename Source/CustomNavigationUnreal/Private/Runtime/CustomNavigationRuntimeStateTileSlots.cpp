// Created by Stalker7274

#include "Build/CustomNavigationTiledRegion.h"
#include "Data/Struct/CustomNavigationTileAdmission.h"
#include "Data/Struct/CustomNavigationTileDecision.h"
#include "Runtime/CustomNavigationRuntimeState.h"

FCustomNavRuntimeState::FRequestId FCustomNavRuntimeState::StartStreaming(
	FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released)
{
	CancelPreparation(Region);
	CancelBake(Region);
	RetireMesh(Region, Released);
	Released.Geometry.Add(MoveTemp(Region.Geometry));
	Region.Outcome = FCustomNavBuildOutcome();
	Region.Outcome.Status = ECustomNavBuildStatus::NoGeometry;
	Region.Pending.bHasNewGeometry = false;
	Region.Revision = ++LastRevision;
	BuildOrder.Remove(Region.Request.Key);
	return CompleteUnchanged(Region);
}

void FCustomNavRuntimeState::ChangeTile(FCustomNavRuntimeRegion& Region, const FCustomNavTileAdmission& Request,
	FCustomNavTileDecision& InOutDecision, FCustomNavReleasedData& Released)
{
	const FIntPoint& Coord = Request.Key.Coord;
	FCustomNavTileSlot& Slot = Region.TileSlots.FindOrAdd(Coord);
	for (const FRequestId Id : Slot.Waiting)
	{
		Builds.Finish(Id, ECustomNavBuildStatus::Superseded, FCustomNavDiagnostics(), UnpublishedRevision);
	}
	Slot.Waiting.Reset();
	Slot.PendingUnloadGeneration = Request.Kind == ECustomNavTileRequestKind::Unload
									 ? InOutDecision.Generation
									 : FCustomNavTileTarget::UnloadedGeneration;
	if (Request.Kind == ECustomNavTileRequestKind::Load)
	{
		InOutDecision.Generation = ++LastTileGeneration;
	}
	Released.Geometry.Add(MoveTemp(Slot.Target.Geometry));
	Slot.Target = FCustomNavTileTarget();
	if (Request.Kind != ECustomNavTileRequestKind::Unload)
	{
		Slot.Target.Generation = InOutDecision.Generation;
		Slot.Target.DesiredRevision = ++LastTileRevision;
		Slot.Target.Source = Request.Source;
		Slot.Target.InputRevision =
			Slot.Target.IsReadingRegistry() ? Region.GeometryRegistry.GetLatestRevision() : Request.InputRevision;
		Slot.Target.Geometry = InOutDecision.Geometry;
	}
	QueueTile(Region, Coord, Released);
}

void FCustomNavRuntimeState::QueueTile(
	FCustomNavRuntimeRegion& Region, const FIntPoint& Coord, FCustomNavReleasedData& Released)
{
	StageTile(Region, Coord, Released);
	RestartTileBuild(Region, Released);
}

void FCustomNavRuntimeState::StageTile(
	FCustomNavRuntimeRegion& Region, const FIntPoint& Coord, FCustomNavReleasedData& Released)
{
	FCustomNavTileTarget& Pending = Region.Pending.Tiles.FindOrAdd(Coord);
	Released.Geometry.Add(MoveTemp(Pending.Geometry));
	// A tile with incomplete input is unloaded for the builder, so the other tiles are published without it.
	FCustomNavTileSlot& Slot = Region.TileSlots.FindChecked(Coord);
	Slot.bIsBakeable = Slot.Target.IsLoaded() && FindMissingInput(Region, Coord).IsEmpty();
	Pending = Slot.bIsBakeable ? Slot.Target : FCustomNavTileTarget();
	// A running bake of another tile stays useful for the new build.
	if (Region.RunningBake.Coord == Coord)
	{
		CancelBake(Region);
	}
}

void FCustomNavRuntimeState::RestartTileBuild(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released)
{
	CancelPreparation(Region);
	RetireMesh(Region, Released);
	Region.Outcome = FCustomNavBuildOutcome();
	Region.Revision = ++LastRevision;
	Region.BuildId = MakeRequestId();
	BuildOrder.RemoveSingle(Region.Request.Key);
	BuildOrder.Add(Region.Request.Key);
}

void FCustomNavRuntimeState::ResolveTileWaiters(FCustomNavRuntimeRegion& Region, const ECustomNavBuildStatus Status,
	const FCustomNavDiagnostics& Diagnostics, FCustomNavReleasedData& Released)
{
	const bool bIsPublished = Status == ECustomNavBuildStatus::Success || FCustomNavTiledRegion::IsEmptyStatus(Status);
	const FRevision Revision = bIsPublished ? Region.Revision : UnpublishedRevision;
	for (const TPair<FIntPoint, FRequestId>& Pair : Region.GeometryRequests)
	{
		Builds.Finish(Pair.Value, Status, Diagnostics, Revision);
	}
	Region.GeometryRequests.Reset();
	for (TMap<FIntPoint, FCustomNavTileSlot>::TIterator It(Region.TileSlots); It; ++It)
	{
		FCustomNavTileSlot& Slot = It.Value();
		for (const FRequestId Id : Slot.Waiting)
		{
			FinishTile(Region, Id, Status, Diagnostics, Revision);
		}
		Slot.Waiting.Reset();
		Slot.PendingUnloadGeneration = FCustomNavTileTarget::UnloadedGeneration;
		Released.Geometry.Add(MoveTemp(Slot.Settled.Geometry));
		Slot.Settled = Slot.Target;
		if (!Slot.Target.IsLoaded())
		{
			It.RemoveCurrent();
		}
	}
}

void FCustomNavRuntimeState::CancelTile(
	const FCustomNavBuildRecord& Record, const FRequestId Id, FCustomNavReleasedData& Released)
{
	FCustomNavRuntimeRegion* const Region = FindInstance(Record.Key, Record.RegionInstanceId);
	check(Region != nullptr);
	const FIntPoint Coord = Record.Tile.Coord;
	FCustomNavTileSlot& Slot = Region->TileSlots.FindChecked(Coord);
	const int32 NumRemoved = Slot.Waiting.RemoveSingle(Id);
	check(NumRemoved == 1);
	Builds.Finish(Id, ECustomNavBuildStatus::Cancelled, FCustomNavDiagnostics(), UnpublishedRevision);
	if (!Slot.Waiting.IsEmpty())
	{
		return;
	}
	Slot.PendingUnloadGeneration = FCustomNavTileTarget::UnloadedGeneration;
	if (Slot.Target.IsSameAs(Slot.Settled))
	{
		return;
	}
	Released.Geometry.Add(MoveTemp(Slot.Target.Geometry));
	Slot.Target = Slot.Settled;
	if (Slot.Target.IsLoaded())
	{
		Slot.Target.DesiredRevision = ++LastTileRevision;
	}
	if (Slot.Target.IsReadingRegistry())
	{
		// The declared geometry may have changed since the tile was settled.
		Slot.Target.InputRevision = Region->GeometryRegistry.GetLatestRevision();
	}
	// A request waits only for an unfinished build, so the builder is awake and takes the withdrawal without a wake-up.
	QueueTile(*Region, Coord, Released);
}

void FCustomNavRuntimeState::RenewBuild(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released)
{
	// A running turn keeps the old builder state until it ends; its bookkeeping no longer applies to the new state.
	CancelPreparation(Region);
	CancelBake(Region);
	Released.Builds.Add(MoveTemp(Region.Build));
	Region.Build = MakeShared<FCustomNavRegionBuild, ESPMode::ThreadSafe>();
	Region.TileCacheBytes = 0;
	Region.PreparationCancellation.Reset();
	Region.RunningBake = FCustomNavRunningBake();
}

void FCustomNavRuntimeState::ReleaseTiles(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released)
{
	for (TPair<FIntPoint, FCustomNavTileSlot>& Pair : Region.TileSlots)
	{
		check(Pair.Value.Waiting.IsEmpty());
		Released.Geometry.Add(MoveTemp(Pair.Value.Target.Geometry));
		Released.Geometry.Add(MoveTemp(Pair.Value.Settled.Geometry));
	}
	Region.TileSlots.Empty();
	for (TPair<FIntPoint, FCustomNavTileTarget>& Pair : Region.Pending.Tiles)
	{
		Released.Geometry.Add(MoveTemp(Pair.Value.Geometry));
	}
	Region.Pending.Tiles.Empty();
	check(Region.GeometryRequests.IsEmpty());
	Released.Contributions.Add(Region.GeometryRegistry.Reset());
}
