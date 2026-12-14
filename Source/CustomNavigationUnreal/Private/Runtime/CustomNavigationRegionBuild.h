// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Build/CustomNavigationTiledRegion.h"
#include "Data/Struct/CustomNavigationBuildToken.h"
#include "Runtime/CustomNavigationChunkBoundsCache.h"

struct FCustomNavBuildOutcome;
struct FCustomNavBuildTurn;
struct FCustomNavCancellation;

/**
 * Tiles of one runtime region: what is dirty, baked and published. Used by the builder thread only, so baking and
 * assembling need no lock. It survives from build to build, which lets an update rebake only the tiles it touches.
 */
class FCustomNavRegionBuild
{
public:
	using FRevision = FCustomNavTiledRegion::FRevision;

	/** Applies what was submitted since the last turn. Tiles it touches lose their unpublished results. */
	[[nodiscard]] bool Absorb(const FCustomNavBuildTurn& Turn);
	/** The tile to bake next; false when every dirty tile has a result and the region can be published. */
	[[nodiscard]] bool FindNextTile(FIntPoint& OutCoord) const;
	[[nodiscard]] static FCustomNavBuildToken MakeToken(const FCustomNavBuildTurn& Turn, const FIntPoint& Coord);
	/** Bakes one tile from the geometry of the turn. The result carries the status; it is not staged yet. */
	[[nodiscard]] FCustomNavTileOutputPtr BakeTile(
		const FCustomNavBuildTurn& Turn, const FIntPoint& Coord, const FCustomNavCancellation& Cancellation) const;
	/** Keeps the result of a finished tile for the next publication. */
	void Stage(const FCustomNavTileOutputPtr& Output);
	/** Puts the whole region together from new and cached tiles. Changes nothing until Commit. */
	[[nodiscard]] FCustomNavBuildOutcome Assemble(const FCustomNavBuildTurn& Turn) const;
	/** The assembled outcome was published: its new tiles become the cache. */
	void Commit(FRevision Revision);
	/** The build failed: its new tiles are dropped and stay dirty, so the next submission bakes them again. */
	void Discard();

private:
	FCustomNavTiledRegion Tiles;
	FCustomNavChunkBoundsCache ChunkBounds;
};

using FCustomNavRegionBuildPtr = TSharedPtr<FCustomNavRegionBuild, ESPMode::ThreadSafe>;
