// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Tests/CustomNavigationTileBuildTimes.h"

#if WITH_DEV_AUTOMATION_TESTS

/** Measurements of one build mode on the baseline scene; see FCustomNavTileBaseline. */
struct FCustomNavTileBaselineSample
{
	/** First build of the whole region. */
	FCustomNavTileBuildTimes Build;
	/** Rebuild after one obstacle appears inside tile (1, 1), until the changed route can be queried. */
	FCustomNavTileBuildTimes Edit;
	/** Mesh published for the edit. */
	FCustomNavRegionMeshPtr Mesh;
	/** Length of the default scene route on Mesh [cm]. */
	double RouteLength = 0.0;
	/** Tiled builds: serialized tile data kept for reuse besides Mesh [bytes]. */
	int64 TileCacheBytes = 0;
};

#endif
