// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationTileContribution.h"
#include "Data/Struct/CustomNavigationTileContributor.h"

class FCustomNavTileGrid;

/**
 * Declared geometry of a streaming region by tile coordinate, whether the tiles are loaded or not. A copy is an immutable
 * snapshot: a later change of the original replaces its map and leaves the copy alone.
 */
class FCustomNavGeometryRegistry
{
public:
	using FRevision = uint64;

	/** The contribution of the coordinate; Missing with revision zero when it was never declared. */
	[[nodiscard]] const FCustomNavTileContribution& Get(const FIntPoint& Coord) const;
	/** Revision of the last change of any coordinate; zero before the first one. */
	[[nodiscard]] FRevision GetLatestRevision() const { return LatestRevision; }
	/** Replaces the contribution of the coordinate. Returns the old map, so the caller can free it outside its lock. */
	[[nodiscard]] FCustomNavTileContributionMapPtr Set(
		const FIntPoint& Coord, const FCustomNavTileContribution& Contribution);
	/** Forgets every coordinate. Returns the old map, as Set does. */
	[[nodiscard]] FCustomNavTileContributionMapPtr Reset();
	/** Coordinates whose tile the input bounds of the tile reach but whose geometry is missing, in grid order. */
	[[nodiscard]] TArray<FIntPoint> FindMissingTiles(const FCustomNavTileGrid& Grid, const FIntPoint& TileCoord) const;
	/**
	 * Every coordinate a bake of the tile depends on, in grid order: those whose tile its input bounds reach, and those
	 * whose geometry reaches into them from further away.
	 */
	[[nodiscard]] TArray<FCustomNavTileContributor> FindContributors(
		const FCustomNavTileGrid& Grid, const FIntPoint& TileCoord) const;
	/**
	 * FindContributors would still return Contributors, which it returned when GetLatestRevision was CoverageRevision. Only
	 * looks at the contributors and at what was declared since.
	 */
	[[nodiscard]] bool IsCurrent(const FCustomNavTileGrid& Grid, const FIntPoint& TileCoord,
		const TArray<FCustomNavTileContributor>& Contributors, FRevision CoverageRevision) const;
	/** Geometry with these bounds reaches into what a bake of the tile reads. */
	[[nodiscard]] static bool IsReaching(
		const FCustomNavTileGrid& Grid, const FIntPoint& TileCoord, const FBox& Bounds);
	/** The input bounds of the tile reach the tile of Coord, so a bake needs its geometry to be declared. */
	[[nodiscard]] static bool IsRequired(
		const FCustomNavTileGrid& Grid, const FIntPoint& TileCoord, const FIntPoint& Coord);

private:
	/** Geometry declared after Revision reaches into what a bake of the tile reads. */
	[[nodiscard]] bool IsReachedSince(
		const FCustomNavTileGrid& Grid, const FIntPoint& TileCoord, FRevision Revision) const;

	static const FCustomNavTileContribution MissingContribution;

	FCustomNavTileContributionMapPtr Contributions;
	FRevision LatestRevision = 0;
};
