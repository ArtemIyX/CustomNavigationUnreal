// Created by Stalker7274

#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Data/Struct/CustomNavigationCollectionStamp.h"
#include "Data/Struct/CustomNavigationFrozenTileBatch.h"
#include "Build/CustomNavigationTiledRegion.h"
#include "Data/Struct/CustomNavigationTileInput.h"
#include "Data/Struct/CustomNavigationTileOutput.h"
#include "Build/CustomNavigationRecastBuilder.h"
#include "Build/CustomNavigationSnapshot.h"
#include "Data/Struct/CustomNavigationSnapshotFrame.h"
#include "Data/Struct/CustomNavigationSnapshotTile.h"
#include "Build/CustomNavigationTileGrid.h"
#include "HAL/PlatformTime.h"

void UCustomNavigationWorldSubsystem::ResetTiles(FRegionRecord& Record)
{
	if (!Record.Settings.bBuildTiles)
	{
		Record.Tiles.Reset();
		return;
	}
	if (!Record.Tiles.IsValid())
	{
		Record.Tiles = MakeShared<FCustomNavTiledRegion>();
	}
	Record.Tiles->Reset(Record.WorldBounds, Record.Settings, Record.DesiredRevision);
}

void UCustomNavigationWorldSubsystem::MarkTilesDirty(FRegionRecord& Record, const TArray<FIntPoint>& Coords)
{
	check(Record.Tiles.IsValid());
	FCustomNavTiledRegion& Tiles = *Record.Tiles;
	for (const FIntPoint& Coord : Coords)
	{
		// Its result would be discarded anyway: the tile now needs the newer geometry. A frozen batch still uses it.
		if (!Tiles.IsFrozen() && Tiles.IsRunning(Coord) && Record.RunningCancellation.IsValid())
		{
			Record.RunningCancellation->Cancel();
		}
	}
	Tiles.MarkDirty(Coords, Record.DesiredRevision);
}

bool UCustomNavigationWorldSubsystem::IsAffectedBy(const FRegionRecord& Record, const FBox& Bounds)
{
	if (!Record.WorldBounds.IsValid)
	{
		return false;
	}
	// Outer tiles collect past the region's edge, so use their padded input bounds.
	if (Record.Tiles.IsValid() && Record.Tiles->GetGrid().IsValid())
	{
		return Record.Tiles->GetGrid().IsAffectedBy(Bounds);
	}
	return Record.WorldBounds.Intersect(Bounds);
}

uint64 UCustomNavigationWorldSubsystem::RetryTiles(FRegionRecord& Record)
{
	check(Record.Tiles.IsValid());
	const FCustomNavTiledRegion& Tiles = *Record.Tiles;
	const TArray<FIntPoint> Coords = Tiles.HasDirtyTiles() ? Tiles.GetDirtyTiles() : Tiles.GetGrid().GetAllTiles();
	MarkDirty(Record);
	MarkTilesDirty(Record, Coords);
	return Record.DesiredRevision;
}

bool UCustomNavigationWorldSubsystem::TryStartTileBuild(const FCustomNavRegionKey& Key)
{
	FRegionRecord* const Record = Regions.Find(Key);
	check(Record != nullptr && Record->Tiles.IsValid());
	Record->bPending = false;
	const FCustomNavTiledRegion& Tiles = *Record->Tiles;
	if (!Tiles.GetGrid().IsValid())
	{
		FCustomNavDiagnostics Diagnostics = Tiles.GetGridDiagnostics();
		FinishWithoutWorker(*Record, ECustomNavBuildStatus::InvalidInput, MoveTemp(Diagnostics));
		return false;
	}
	if (Tiles.IsFrozen())
	{
		return StartFrozenTile(*Record);
	}
	if (ShouldFreezeTiles(*Record))
	{
		return FreezeTiles(Key);
	}
	FIntPoint Coord;
	if (!Tiles.FindNextTile(Coord))
	{
		PublishTiles(*Record);
		return false;
	}
	FCustomNavTileInput Input;
	if (CollectTile(Key, Coord, Input) != ETileCollectionResult::Collected)
	{
		return false;
	}
	// Looked up again: providers may have added regions, which moves the records.
	return DispatchTile(Regions.FindChecked(Key), Input);
}

bool UCustomNavigationWorldSubsystem::IsTileBatchDue(const FRegionRecord& Record, const double Time) const
{
	if (!Record.Tiles.IsValid())
	{
		return false;
	}
	if (Record.Tiles->IsFrozen())
	{
		return true;
	}
	// Changes of some tiles must not delay the others past the latency limit. Once every missing tile was interrupted,
	// only freezing the batch helps; without stale publication another attempt keeps to the normal pace.
	const bool bCanFreeze =
		Policy.bPublishStaleUnderChurn && Record.Tiles->CanFreezeWithinBudget(Policy.MaxFrozenSnapshotBytes);
	return IsStarving(Record, Time) && (bCanFreeze || Record.Tiles->HasUntriedTile());
}

bool UCustomNavigationWorldSubsystem::ShouldFreezeTiles(const FRegionRecord& Record) const
{
	const FCustomNavTiledRegion& Tiles = *Record.Tiles;
	// Tiles that were never interrupted are baked one by one first, so the collection of a frozen batch is limited to
	// the tiles that really keep changing.
	return Policy.bPublishStaleUnderChurn && Tiles.CanFreezeWithinBudget(Policy.MaxFrozenSnapshotBytes)
		&& IsStarving(Record, Now()) && Tiles.HasTilesToBake() && !Tiles.HasUntriedTile();
}

bool UCustomNavigationWorldSubsystem::FreezeTiles(const FCustomNavRegionKey& Key)
{
	// Retry within this pass so a move discovered by collection does not force us to wait for another moving frame.
	// Keep the retry bounded because a provider may re-enter and invalidate on every collection.
	constexpr int32 MaxCollectionAttempts = 2;
	for (int32 Attempt = 0; Attempt < MaxCollectionAttempts; ++Attempt)
	{
		const FRegionRecord& Record = Regions.FindChecked(Key);
		const TArray<FIntPoint> Coords = Record.Tiles->GetUnbuiltTiles();
		FCustomNavFrozenTileBatch Batch;
		Batch.Revision = Record.DesiredRevision;
		Batch.CollectTime = Now();
		Batch.Inputs.Reserve(Coords.Num());
		const uint64 BudgetBytes = Policy.MaxFrozenSnapshotBytes;
		uint64 RetainedBytes = 0;
		ETileCollectionResult Result = ETileCollectionResult::Collected;
		for (const FIntPoint& Coord : Coords)
		{
			FCustomNavTileInput Input;
			Result = CollectTile(Key, Coord, Input);
			if (Result != ETileCollectionResult::Collected)
			{
				break;
			}
			if (Input.Output->Status == ECustomNavBuildStatus::NoGeometry)
			{
				Input.Snapshot.Reset();
			}
			const uint64 SnapshotBytes = Input.Snapshot.IsValid() ? Input.Snapshot->GetRetainedSize() : 0;
			if (SnapshotBytes > BudgetBytes - RetainedBytes)
			{
				FRegionRecord& PendingRecord = Regions.FindChecked(Key);
				PendingRecord.Tiles->RejectFreezeBudget(BudgetBytes);
				PendingRecord.bPending = true;
				EnqueuePending(Key);
				UE_LOG(LogCustomNavigation, Verbose,
					TEXT("Region %s exceeded its %llu byte frozen snapshot budget; collecting tiles incrementally"),
					*Key.ToString(), BudgetBytes);
				return false;
			}
			RetainedBytes += SnapshotBytes;
			Batch.Inputs.Add(MoveTemp(Input));
		}

		if (Result != ETileCollectionResult::Collected)
		{
			if (Result == ETileCollectionResult::Interrupted && Policy.bPublishStaleUnderChurn)
			{
				// Recompute the revision and missing tiles instead of retaining any input from the old attempt.
				continue;
			}
			return false;
		}

		FRegionRecord& FrozenRecord = Regions.FindChecked(Key);
		UE_LOG(LogCustomNavigation, Verbose, TEXT("Region %s under churn: %d tiles frozen at rev %llu"),
			*Key.ToString(), Batch.Inputs.Num(), Batch.Revision);
		FrozenRecord.bPending = false;
		FrozenRecord.Tiles->Freeze(MoveTemp(Batch));
		return StartFrozenTile(FrozenRecord);
	}
	return false;
}

bool UCustomNavigationWorldSubsystem::StartFrozenTile(FRegionRecord& Record)
{
	if (DiscardObsoleteFrozenBatch(Record))
	{
		return false;
	}
	FCustomNavTileInput Input;
	if (!Record.Tiles->TakeFrozenInput(Input))
	{
		PublishTiles(Record);
		return false;
	}
	return DispatchTile(Record, Input);
}

UCustomNavigationWorldSubsystem::ETileCollectionResult UCustomNavigationWorldSubsystem::CollectTile(
	const FCustomNavRegionKey& Key, const FIntPoint& Coord, FCustomNavTileInput& OutInput)
{
	FRegionRecord* Record = Regions.Find(Key);
	check(Record != nullptr && Record->Tiles.IsValid());
	// Copy what the build needs: providers may re-enter the subsystem and change the map.
	const FCustomNavTileGrid Grid = Record->Tiles->GetGrid();
	const FCustomNavBuildSettings Settings = Record->Settings;
	FCustomNavCollectionStamp Stamp = MakeCollectionStamp(*Record);
	Stamp.TileCoord = Coord;
	Record = nullptr;

	// --- Collection (game thread), from the tile's padded input bounds ---
	const uint64 StartCycles = FPlatformTime::Cycles64();
	FCustomNavDiagnostics Diagnostics;
	FCustomNavGeometryCollector Collector(Diagnostics);
	FCustomNavGeometryRequest GeometryRequest;
	GeometryRequest.WorldBounds = Grid.GetInputBounds(Coord);
	GeometryRequest.KeepBounds = Grid.GetClipBounds(Coord);
	GeometryRequest.AgentProfile = Key.AgentProfile;
	GeometryRequest.MaxSlopeDegrees = Settings.MaxSlopeDegrees;
	bool bDynamicUnsupported = false;
	TArray<FBox> ObservedChanges;
	const bool bIsCollected =
		CollectGeometry(GeometryRequest, Collector, Diagnostics, bDynamicUnsupported, &ObservedChanges);

	// Collection can discover a move before the provider's next poll. Reject this stamp before staging any tile that
	// was collected against different geometry from the rest of the batch.
	for (const FBox& Bounds : ObservedChanges)
	{
		InvalidateGeometry(Bounds);
	}
	Record = FindCollectedRecord(Stamp, Diagnostics, true);
	if (!Record)
	{
		return ETileCollectionResult::Failed;
	}
	if (Record->DesiredRevision != Stamp.DesiredRevision)
	{
		Record->Tiles->MarkCollectionInterrupted(Coord);
		return ETileCollectionResult::Interrupted;
	}
	if (!bIsCollected)
	{
		FailTileBatch(*Record, Coord, ECustomNavBuildStatus::CollectionFailed, MoveTemp(Diagnostics));
		return ETileCollectionResult::Failed;
	}

	// --- Validation + freeze (game thread) ---
	const TSharedRef<FCustomNavBuildSnapshot, ESPMode::ThreadSafe> Snapshot =
		MakeShared<FCustomNavBuildSnapshot, ESPMode::ThreadSafe>();
	const TSharedRef<FCustomNavTileOutput, ESPMode::ThreadSafe> Output =
		MakeShared<FCustomNavTileOutput, ESPMode::ThreadSafe>();
	Output->Status = CustomNavigation::BuildSnapshot(
		MakeToken(Stamp), Grid.MakeSnapshotFrame(Coord), Settings, Collector.GetChunks(), *Snapshot, Diagnostics);
	if (Output->Status != ECustomNavBuildStatus::Success && Output->Status != ECustomNavBuildStatus::NoGeometry)
	{
		FailTileBatch(*Record, Coord, Output->Status, MoveTemp(Diagnostics));
		return ETileCollectionResult::Failed;
	}
	Output->Coord = Coord;
	Output->SourceRevision = Stamp.DesiredRevision;
	Output->CollectMs = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - StartCycles);
	Output->bIsDynamicUnsupported = bDynamicUnsupported;
	Output->Diagnostics = MoveTemp(Diagnostics);
	OutInput.Snapshot = Snapshot;
	OutInput.Output = Output;
	return ETileCollectionResult::Collected;
}

bool UCustomNavigationWorldSubsystem::DispatchTile(FRegionRecord& Record, const FCustomNavTileInput& Input)
{
	const TSharedRef<FCustomNavBuildSnapshot, ESPMode::ThreadSafe> Snapshot = Input.Snapshot.ToSharedRef();
	const TSharedRef<FCustomNavTileOutput, ESPMode::ThreadSafe> Output = Input.Output.ToSharedRef();
	if (Output->Status == ECustomNavBuildStatus::NoGeometry)
	{
		// Nothing to bake: the tile is empty in this batch, and an earlier tile of its slot is removed on publication.
		Record.Tiles->Stage(Output);
		AdvanceTiles(Record);
		return false;
	}
	Snapshot->Tile = Record.Tiles->GetGrid().MakeSnapshotTile(Output->Coord);
	Output->NumInputTriangles = Snapshot->NumTriangles();
	// The worker's outcome replaces the snapshot's.
	Output->Status = ECustomNavBuildStatus::None;
	Record.Tiles->SetRunning(Output);
	DispatchBuild(Record, Snapshot, FCustomNavDiagnostics(), Output->bIsDynamicUnsupported);
	return true;
}
