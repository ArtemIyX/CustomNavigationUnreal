// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationPathRequest.h"
#include "Data/Struct/CustomNavigationPathResult.h"
#include "Data/Struct/CustomNavigationTileCompletion.h"

#if WITH_DEV_AUTOMATION_TESTS

/** What FCustomNavRuntimeTileClient saw on its thread; the test checks it afterwards. */
struct FCustomNavRuntimeTileClientReport
{
	TArray<FCustomNavTileCompletion> Loads;
	TArray<FCustomNavTileCompletion> Unloads;
	FCustomNavPathRequest PathRequest;
	FCustomNavPathResult Path;
	int32 NumSubmitted = 0;
	int32 NumBakes = 0;
	/** Every chunk the client submitted was alive while its tile was loaded, after the client dropped it. */
	uint8 bWasInputAlive : 1 = 0;
	/** Every chunk was freed once its tile was unloaded. */
	uint8 bWasInputReleased : 1 = 0;
	uint8 bIsFinished : 1 = 0;
	uint8 bHasUsedGameThread : 1 = 0;
};

#endif
