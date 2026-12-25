// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationBuildOutcome.h"
#include "Data/Struct/CustomNavigationMeshAllocationSizes.h"
#include "Data/Struct/CustomNavigationRegionKey.h"
#include "Data/Struct/CustomNavigationTileOutput.h"

/**
 * The outcome of a region build together with everything it was made from. It is published only while all of that still is
 * what the region wants, see FCustomNavPublicationGuard. Owned by the builder: a refused one frees its mesh with it.
 */
struct FCustomNavPublicationCandidate
{
	FCustomNavRegionKey Key;
	uint64 RegionInstanceId = 0;
	uint64 CoordinateFrame = 0;
	uint64 GridRevision = 0;
	uint64 Revision = 0;
	uint64 BuildId = 0;
	/** Streaming regions: revision of the declared geometry the build saw. Later declarations may reach its tiles. */
	uint64 CoverageRevision = 0;
	/**
	 * Caller-driven and streaming regions: the tiles the outcome was made from, or the one that failed. Empty for a region
	 * that is built from one submission, whose Revision says it all.
	 */
	TArray<FCustomNavTileOutputPtr> Tiles;
	/** Tiles is meant to hold every tile of the region; 0 when one of them failed. */
	uint8 bIsWholeRegion : 1 = 0;
	FCustomNavBuildOutcome Outcome;
	/** Size of the mesh, measured before the lock: the retained limit needs it once readers are the only holders. */
	FCustomNavMeshAllocationSizes MeshBytes;
};
