// Created by Stalker7274

#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Navigation/CustomNavigationCollectionStamp.h"
#include "Navigation/CustomNavigationTiledRegion.h"
#include "Navigation/CustomNavigationTileOutput.h"
#include "Navigation/Internal/CustomNavigationRecastBuilder.h"
#include "Navigation/Internal/CustomNavigationSnapshot.h"
#include "Navigation/Internal/CustomNavigationSnapshotFrame.h"
#include "Navigation/Internal/CustomNavigationSnapshotTile.h"
#include "Navigation/Internal/CustomNavigationTileGrid.h"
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
		// Its result would be discarded anyway: the tile now needs the newer geometry.
		if (Tiles.IsRunning(Coord) && Record.RunningCancellation.IsValid())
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
	// Outer tiles rasterize geometry past the region's edge, within the clip slack, so edits there change them too.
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
	FIntPoint Coord;
	if (!Tiles.FindNextTile(Coord))
	{
		PublishTiles(*Record);
		return false;
	}
	return CollectTile(Key, Coord);
}

bool UCustomNavigationWorldSubsystem::CollectTile(const FCustomNavRegionKey& Key, const FIntPoint& Coord)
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
	const bool bIsCollected = CollectGeometry(GeometryRequest, Collector, Diagnostics, bDynamicUnsupported);

	Record = FindCollectedRecord(Stamp, Diagnostics);
	if (!Record)
	{
		return false;
	}
	if (!bIsCollected)
	{
		FailTileBatch(*Record, Coord, ECustomNavBuildStatus::CollectionFailed, MoveTemp(Diagnostics));
		return false;
	}

	// --- Validation + freeze (game thread) ---
	const TSharedRef<FCustomNavBuildSnapshot, ESPMode::ThreadSafe> Snapshot =
		MakeShared<FCustomNavBuildSnapshot, ESPMode::ThreadSafe>();
	const TSharedRef<FCustomNavTileOutput, ESPMode::ThreadSafe> Output =
		MakeShared<FCustomNavTileOutput, ESPMode::ThreadSafe>();
	Output->Status = CustomNavigation::BuildSnapshot(
		MakeToken(Stamp), Grid.MakeSnapshotFrame(Coord), Settings, Collector.GetChunks(), *Snapshot, Diagnostics);
	Output->Coord = Coord;
	Output->SourceRevision = Stamp.DesiredRevision;
	Output->CollectMs = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - StartCycles);
	Output->bIsDynamicUnsupported = bDynamicUnsupported;
	Output->Diagnostics = MoveTemp(Diagnostics);
	return DispatchTile(*Record, Snapshot, Output);
}

bool UCustomNavigationWorldSubsystem::DispatchTile(FRegionRecord& Record,
	const TSharedRef<FCustomNavBuildSnapshot, ESPMode::ThreadSafe>& Snapshot,
	const TSharedRef<FCustomNavTileOutput, ESPMode::ThreadSafe>& Output)
{
	if (Output->Status == ECustomNavBuildStatus::NoGeometry)
	{
		// Nothing to bake: the tile is empty in this batch, and an earlier tile of its slot is removed on publication.
		Record.Tiles->Stage(Output);
		AdvanceTiles(Record);
		return false;
	}
	if (Output->Status != ECustomNavBuildStatus::Success)
	{
		FailTileBatch(Record, Output->Coord, Output->Status, MoveTemp(Output->Diagnostics));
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
