// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/**
 * Where build work runs. The default queues it on the dedicated "CustomNavBuild" FRunnable thread.
 * The work itself pushes its result into the world's completion queue; nothing is posted back to the game thread.
 * Tests replace it to hold a job and run it later deterministically.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavBuildExecutor
{
	TFunction<void(TUniqueFunction<void()>&& Work)> LaunchWorker;

	static TSharedRef<FCustomNavBuildExecutor, ESPMode::ThreadSafe> MakeDefault();
};
