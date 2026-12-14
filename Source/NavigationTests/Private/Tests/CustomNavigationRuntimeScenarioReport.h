// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationBuildCompletion.h"
#include "Data/Struct/CustomNavigationPathRequest.h"
#include "Data/Struct/CustomNavigationPathResult.h"

#if WITH_DEV_AUTOMATION_TESTS

/** What FCustomNavRuntimeScenario saw on its thread; the test checks it afterwards. */
struct FCustomNavRuntimeScenarioReport
{
	FCustomNavBuildCompletion Build;
	FCustomNavBuildCompletion Update;
	FCustomNavPathRequest PathRequest;
	FCustomNavPathResult PathBeforeUpdate;
	FCustomNavPathResult PathAfterUpdate;
	/** The box the update adds in the way of the first route. */
	FBox Obstacle = FBox(ForceInit);
	int32 NumTilesBuilt = 0;
	int32 NumTilesRebuilt = 0;
	uint8 bIsFinished : 1 = 0;
	uint8 bHasUsedGameThread : 1 = 0;
};

#endif
