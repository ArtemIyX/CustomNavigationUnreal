// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationPublicationVerdict.h"
#include "Data/Struct/CustomNavigationCoordinateInput.h"

struct FCustomNavPublicationCandidate;
struct FCustomNavRuntimeRegion;
struct FCustomNavTileContributor;
struct FCustomNavTileOutput;
struct FCustomNavTileSlot;

/**
 * Compares what the builder made with what a region wants now. Changes nothing; the caller holds the runtime lock, and
 * keeps it until it acted on the verdict.
 */
class FCustomNavPublicationGuard
{
public:
	using FRevision = uint64;

	/** The outcome may be published: same build, same grid, and every tile is current. */
	[[nodiscard]] static ECustomNavPublicationVerdict CheckCandidate(
		const FCustomNavRuntimeRegion& Region, const FCustomNavPublicationCandidate& Candidate);
	/**
	 * The tile is baked for its current load, revision and input, whatever happened to other tiles of the region.
	 * @param CoverageRevision Latest declaration the tile is known to be complete for.
	 */
	[[nodiscard]] static ECustomNavPublicationVerdict CheckTile(
		const FCustomNavRuntimeRegion& Region, const FCustomNavTileOutput& Tile, FRevision CoverageRevision);
	/** The coordinates still have the input the contributors name. Inputs may be null when none has. */
	[[nodiscard]] static bool HasSameInputs(
		const FCustomNavCoordinateInputMapPtr& Inputs, const TArray<FCustomNavTileContributor>& Contributors);

private:
	[[nodiscard]] static ECustomNavPublicationVerdict CheckResidentTile(
		const FCustomNavRuntimeRegion& Region, const FCustomNavTileOutput& Tile);
	[[nodiscard]] static ECustomNavPublicationVerdict CheckStreamingTile(
		const FCustomNavRuntimeRegion& Region, const FCustomNavTileOutput& Tile, FRevision CoverageRevision);
	/** The region wants exactly this many tiles. With every candidate tile current, that makes the sets equal. */
	[[nodiscard]] static bool HasTileCount(const FCustomNavRuntimeRegion& Region, int32 NumTiles);
	/** The slot's tile is loaded and none of its input is missing, so it belongs into the navmesh. */
	[[nodiscard]] static bool IsBakeable(
		const FCustomNavRuntimeRegion& Region, const FIntPoint& Coord, const FCustomNavTileSlot& Slot);
};
