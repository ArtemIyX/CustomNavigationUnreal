// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationTileOutput.h"

/** One non-empty tile of a candidate navmesh: either baked in the current batch or reinstalled from the cache. */
struct FCustomNavTileCandidate
{
	FCustomNavTileOutputPtr Output;
	/** Baked in the batch being published; 0 when the cached data of an earlier batch is reinstalled. */
	uint8 bIsRebuilt : 1 = 0;
};
