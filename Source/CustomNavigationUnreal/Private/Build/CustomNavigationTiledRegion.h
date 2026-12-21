// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/CustomNavigationTypes.h"
#include "Data/Struct/CustomNavigationFrozenTileBatch.h"
#include "Data/Struct/CustomNavigationTileCandidate.h"
#include "Data/Struct/CustomNavigationTileOutput.h"
#include "Build/CustomNavigationTileGrid.h"

/**
 * Tile bookkeeping of one tiled region. Not synchronized: the world subsystem uses it on the game thread, the runtime on
 * its builder thread.
 *
 * Dirty tiles carry the desired revision of their latest change. A batch is the set of dirty tiles: each is collected
 * and baked on its own, and its result is staged. A staged result is current while no later change touched the tile; a
 * change drops it, so the tile is baked again. Once every dirty tile has a current staged result the batch publishes:
 * the staged results replace the cached ones, and the cache keeps every tile of the last publication for reuse.
 * A failed batch drops its staged results but keeps its dirty tiles, so a retry rebakes exactly those.
 *
 * Changes that arrive faster than a batch is baked would keep it from ever completing. The region remembers which tiles
 * lost work to a change, and the subsystem can freeze the batch: the missing tiles are collected at one revision, and
 * later changes wait for the next batch instead of dropping results. The frozen batch publishes that revision.
 */
class FCustomNavTiledRegion
{
public:
	using FRevision = uint64;

	/** Stage name for batch-level diagnostics. */
	static const FName StageName;

	/** Starts over with new bounds or settings: derives the grid, drops every result and marks every tile dirty. */
	void Reset(const FBox& RegionBounds, const FCustomNavBuildSettings& Settings, FRevision Revision);
	/** Starts over with new bounds or settings like Reset, but marks no tile dirty: the owner decides which ones exist. */
	void Clear(const FBox& RegionBounds, const FCustomNavBuildSettings& Settings);
	/** Forgets everything about the tile: its dirty mark and its staged and cached results. */
	void Remove(const FIntPoint& Coord);
	/**
	 * Starts over like Reset, but with every tile unloaded: nothing is dirty, and a tile belongs to the region from the
	 * moment it is marked dirty until it is unloaded. Batches compose only the tiles that belong to it.
	 */
	void ResetUnloaded(const FBox& RegionBounds, const FCustomNavBuildSettings& Settings);
	/** After ResetUnloaded: the tile leaves the region with its dirty mark and its staged and cached results. */
	void Unload(const FIntPoint& Coord);
	/** Marks the tiles dirty at Revision. Drops their staged results unless the batch is frozen. */
	void MarkDirty(const TArray<FIntPoint>& Coords, FRevision Revision);
	/** Defers this tile behind untried work after its collection was interrupted by a geometry change. */
	void MarkCollectionInterrupted(const FIntPoint& Coord);

	const FCustomNavTileGrid& GetGrid() const { return Grid; }
	/** Why the grid is invalid, if it is. */
	const FCustomNavDiagnostics& GetGridDiagnostics() const { return GridDiagnostics; }

	/**
	 * The dirty tile to bake next, among those without a staged result that are not being baked. Tiles that already lost
	 * work to a change go last, otherwise the longest unchanged tile goes first (grid order breaks ties), so a tile that
	 * keeps changing does not hold up the others.
	 */
	[[nodiscard]] bool FindNextTile(FIntPoint& OutCoord) const;
	/** Some tile still has to be baked before the batch can publish. */
	[[nodiscard]] bool HasTilesToBake() const;
	/** Some tile without a result has not lost work to a change yet: baking it normally may still succeed. */
	[[nodiscard]] bool HasUntriedTile() const;
	/** Dirty tiles without a staged result, in grid order. */
	[[nodiscard]] TArray<FIntPoint> GetUnbuiltTiles() const;
	/** A result collected at Revision belongs to the batch: no later change touched the tile, or the batch is frozen. */
	[[nodiscard]] bool IsCurrent(const FIntPoint& Coord, FRevision Revision) const;
	[[nodiscard]] bool HasDirtyTiles() const { return Dirty.Num() > 0; }
	/** Dirty tiles in grid order. */
	[[nodiscard]] TArray<FIntPoint> GetDirtyTiles() const;

	/** Protects the batch from later changes. Batch holds every unbuilt tile; those without geometry are staged here. */
	void Freeze(FCustomNavFrozenTileBatch&& Batch);
	[[nodiscard]] bool IsFrozen() const { return Frozen.IsSet(); }
	/** Retry a rejected freeze once the budget increases or fewer tiles need snapshots. */
	void RejectFreezeBudget(uint64 BudgetBytes);
	[[nodiscard]] bool CanFreezeWithinBudget(uint64 BudgetBytes) const;
	/** Takes a tile of the frozen batch that still has to be baked; false when none is left. */
	[[nodiscard]] bool TakeFrozenInput(FCustomNavTileInput& OutInput);
	/** Revision the batch publishes: the one it was frozen at, otherwise the region's desired revision. */
	[[nodiscard]] FRevision GetBatchRevision(FRevision DesiredRevision) const;
	/** Scheduler clock when the batch was frozen [s]. The batch must be frozen. */
	[[nodiscard]] double GetFreezeTime() const;

	void Stage(const FCustomNavTileOutputPtr& Output);
	[[nodiscard]] bool TryStage(const FCustomNavTileOutputPtr& Output);
	/** Drops the staged results and unfreezes; the tiles stay dirty. */
	void DiscardBatch();
	/**
	 * Every tile of the grid in grid order: its staged result if any, otherwise its cached one. After ResetUnloaded only
	 * the tiles that have one of them.
	 */
	[[nodiscard]] TArray<FCustomNavTileCandidate> ComposeCandidates() const;
	/** The same for the given tiles only, which must be in grid order. */
	[[nodiscard]] TArray<FCustomNavTileCandidate> ComposeCandidates(const TArray<FIntPoint>& Coords) const;
	/** The staged results become the cache, and the batch is done. Tiles changed after Revision stay dirty. */
	void Commit(FRevision Revision);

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
	/** True if Coord is a better next tile than Best; on a tie Best stays. */
	[[nodiscard]] bool IsBetterNextTile(const FIntPoint& Coord, const FIntPoint& Best) const;
	/** Derives the grid and drops every result and dirty mark. */
	void ResetGrid(const FBox& RegionBounds, const FCustomNavBuildSettings& Settings);
	[[nodiscard]] static int64 GetOutputBytes(const FCustomNavTileOutputPtr& Output);

	FCustomNavTileGrid Grid;
	FCustomNavDiagnostics GridDiagnostics;
	TMap<FIntPoint, FRevision> Dirty;
	TMap<FIntPoint, FCustomNavTileOutputPtr> Staged;
	TMap<FIntPoint, FCustomNavTileOutputPtr> Cache;
	/** Tiles whose staged or running result a change invalidated since the last batch ended. */
	TSet<FIntPoint> Interrupted;
	TOptional<FCustomNavFrozenTileBatch> Frozen;
	uint64 RejectedFreezeBudget = 0;
	int32 RejectedFreezeTileCount = 0;
	TSharedPtr<FCustomNavTileOutput, ESPMode::ThreadSafe> Running;
	int32 TilesBaked = 0;
	/** Set by ResetUnloaded: a tile without a result is unloaded, not missing. */
	uint8 bHasUnloadedTiles : 1 = 0;
};
