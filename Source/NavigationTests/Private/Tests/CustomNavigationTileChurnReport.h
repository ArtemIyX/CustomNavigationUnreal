// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

/** What happened to the region while FCustomNavTileChurnSimulation ran frames. */
struct FCustomNavTileChurnReport
{
	/** New meshes published, stale ones included. */
	int32 NumPublished = 0;
	/** Recast jobs launched. */
	int32 NumJobs = 0;
	/** Longest time without a new mesh, counted from the first simulated frame to the last one [s]. */
	double LongestGap = 0.0;
};

#endif
