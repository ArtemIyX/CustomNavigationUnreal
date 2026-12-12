// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Containers/Queue.h"
#include "Data/Struct/CustomNavigationBuildResult.h"

/**
 * Finished builds of one world, waiting for the game thread. The build thread pushes, the subsystem pops in its tick.
 * Jobs hold a shared reference, so a job that outlives its world still has somewhere to put its result; nobody reads it
 * and it is freed with the last reference.
 */
struct FCustomNavBuildCompletionQueue
{
	TQueue<FCustomNavBuildResult, EQueueMode::Mpsc> Results;
};
