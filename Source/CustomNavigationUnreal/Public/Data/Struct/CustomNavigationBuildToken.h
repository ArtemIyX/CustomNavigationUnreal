// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationRegionKey.h"
#include "Data/Struct/CustomNavigationTileContributor.h"

/** Everything that must match for a completion to be published. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavBuildToken
{
	/** Unique per subsystem instance in the process (never reused). */
	uint64 WorldLifetimeId = 0;
	FCustomNavRegionKey Key;
	uint64 DesiredRevision = 0;
	/** Unique per dispatched job. */
	uint64 RequestId = 0;
	/** Unique per region record: a region removed and requested again under the same key gets a new id. */
	uint64 RegionInstanceId = 0;
	/** World-origin generation at dispatch; the mesh is in that frame. */
	uint64 OriginGeneration = 0;
	/** Region input generation at dispatch: providers, bounds, settings. A result built from other inputs is never published. */
	uint64 InputGeneration = 0;
	/** Tile of a tiled region (FCustomNavTileGrid coordinates), or INDEX_NONE on both axes for a single-region build. */
	FIntPoint TileCoord = FIntPoint(INDEX_NONE, INDEX_NONE);

	// FCustomNavRuntime only; the world subsystem leaves them at zero.
	/** Revision that last replaced the region's grid. */
	uint64 GridRevision = 0;
	/** Load of the tile the bake is for. A tile that is unloaded and loaded again gets another one. */
	uint64 TileGeneration = 0;
	/** Streaming regions: the change that gave the tile its input. Never repeats, unlike the caller's InputRevision. */
	uint64 TileRevision = 0;
	/** Every coordinate the bake reads, in grid order, with its revision. Empty for a tile with input of its own. */
	TArray<FCustomNavTileContributor> InputContributors;

	bool IsTile() const { return TileCoord.X != INDEX_NONE; }
	FString ToString() const;
};
