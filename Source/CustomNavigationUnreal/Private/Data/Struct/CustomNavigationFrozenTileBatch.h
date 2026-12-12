// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationTileInput.h"

/**
 * Input of a batch that later geometry changes must not disturb: every tile without a result, collected in one
 * scheduler pass. Providers only know the current geometry, so collecting the tiles over several passes would mix
 * revisions in one mesh.
 */
struct FCustomNavFrozenTileBatch
{
	/** Desired revision of the region when the tiles were collected. */
	uint64 Revision = 0;
	/** Scheduler clock at the collection [s]. */
	double CollectTime = 0.0;
	/** Tiles still to be baked, in no particular order. */
	TArray<FCustomNavTileInput> Inputs;
};
