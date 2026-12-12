// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

/** Wall-clock split of FCustomNavTileTestEnv::BuildUntilIdle. The manual executor runs jobs inline, so no queue wait. */
struct FCustomNavTileBuildTimes
{
	/** Game thread: geometry collection, snapshots and dispatch [ms]. */
	double FlushMs = 0.0;
	/** Worker jobs run inline, then completion handling, tile assembly and publication on the game thread [ms]. */
	double RunMs = 0.0;
	/** Recast jobs launched. */
	int32 Jobs = 0;
	/** Scheduler passes until nothing was left to build. */
	int32 Passes = 0;
};

#endif
