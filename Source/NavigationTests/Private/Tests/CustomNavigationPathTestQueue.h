// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/** Build jobs launched by the navigation subsystem; they run only when the test runs them. */
struct FCustomNavPathTestQueue
{
	TArray<TUniqueFunction<void()>> Workers;

	void Add(TUniqueFunction<void()>&& Work);
	/** Runs the jobs in launch order, including jobs queued while running. */
	void RunWorkers();
};
