// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Navigation/CustomNavigationTileCandidate.h"
#include "Navigation/CustomNavigationTileOutput.h"
#include "Navigation/Internal/CustomNavigationTileGrid.h"

/**
 * Tile bookkeeping of one tiled region on the game thread.
 *
 * Dirty tiles carry the desired revision of their latest change. A batch is the set of dirty tiles: each is collected
 * and baked on its own, and its result is staged. A staged result is current while no later change touched the tile; a
 * change drops it, so the tile is baked again. Once every dirty tile has a current staged result the batch publishes:
 * the staged results replace the cached ones, and the cache keeps every tile of the last publication for reuse.
 * A failed batch drops its staged results but keeps its dirty tiles, so a retry rebakes exactly those.
 */
class FCustomNavTiledRegion
{
public:
	using FRevision = uint64;

	/** Stage name for batch-level diagnostics. */
	static const FName StageName;

	/** Starts over with new bounds or settings: derives the grid, drops every result and marks every tile dirty. */
	void Reset(const FBox& RegionBounds, const FCustomNavBuildSettings& Settings, FRevision Revision);
	/** Marks the tiles dirty at Revision and drops their staged results. */
	void MarkDirty(const TArray<FIntPoint>& Coords, FRevision Revision);

	const FCustomNavTileGrid& GetGrid() const { return Grid; }
	/** Why the grid is invalid, if it is. */
	const FCustomNavDiagnostics& GetGridDiagnostics() const { return GridDiagnostics; }

	/** First dirty tile, in grid order, that has no staged result and is not being baked. */
	[[nodiscard]] bool FindNextTile(FIntPoint& OutCoord) const;
	/** A result collected at Revision still reflects every change of the tile. */
	[[nodiscard]] bool IsCurrent(const FIntPoint& Coord, FRevision Revision) const;
	[[nodiscard]] bool HasDirtyTiles() const { return Dirty.Num() > 0; }
	/** Dirty tiles in grid order. */
	[[nodiscard]] TArray<FIntPoint> GetDirtyTiles() const;

	void Stage(const FCustomNavTileOutputPtr& Output);
	void DiscardStaged();
	/** Every tile of the grid in grid order: its staged result if any, otherwise its cached one. */
	[[nodiscard]] TArray<FCustomNavTileCandidate> ComposeCandidates() const;
	/** The staged results become the cache, and the batch is done. */
	void Commit();

	/** The partly filled result of the tile being baked; the worker's output completes it. */
	void SetRunning(const TSharedPtr<FCustomNavTileOutput, ESPMode::ThreadSafe>& Output);
	[[nodiscard]] TSharedPtr<FCustomNavTileOutput, ESPMode::ThreadSafe> TakeRunning();
	[[nodiscard]] bool IsRunning(const FIntPoint& Coord) const;

	int32 GetTilesBaked() const { return TilesBaked; }
	/** Bytes of tile data and tile debug geometry held in the cache and the staged results. */
	[[nodiscard]] int64 GetCacheBytes() const;

	/** A tile build that ended with this status leaves the tile without polygons, which is not a failure. */
	[[nodiscard]] static bool IsEmptyStatus(ECustomNavBuildStatus Status);
	[[nodiscard]] static bool HasWalkableTile(const TArray<FCustomNavTileCandidate>& Candidates);
	[[nodiscard]] static bool IsDynamicUnsupported(const TArray<FCustomNavTileCandidate>& Candidates);
	/** Outcome of a batch that left every tile empty: NoWalkableSurface when Recast ran for a tile, else NoGeometry. */
	[[nodiscard]] static ECustomNavBuildStatus GetEmptyBatchStatus(const TArray<FCustomNavTileCandidate>& Candidates);
	/** Diagnostics of the tiles rebuilt for the batch; reused tiles reported theirs when they were built. */
	[[nodiscard]] static FCustomNavDiagnostics GatherDiagnostics(const TArray<FCustomNavTileCandidate>& Candidates);

private:
	[[nodiscard]] static int64 GetOutputBytes(const FCustomNavTileOutputPtr& Output);

	FCustomNavTileGrid Grid;
	FCustomNavDiagnostics GridDiagnostics;
	TMap<FIntPoint, FRevision> Dirty;
	TMap<FIntPoint, FCustomNavTileOutputPtr> Staged;
	TMap<FIntPoint, FCustomNavTileOutputPtr> Cache;
	TSharedPtr<FCustomNavTileOutput, ESPMode::ThreadSafe> Running;
	int32 TilesBaked = 0;
};
