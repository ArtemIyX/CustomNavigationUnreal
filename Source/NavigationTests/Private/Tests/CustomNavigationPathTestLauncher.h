// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

struct FCustomNavPathTestQueue;

/** FCustomNavBuildExecutor::LaunchWorker target that queues a job instead of starting a worker thread. */
struct FCustomNavPathTestLauncher
{
	TSharedRef<FCustomNavPathTestQueue> Queue;

	void operator()(TUniqueFunction<void()>&& Work) const;
};
