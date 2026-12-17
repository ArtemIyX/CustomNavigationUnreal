// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include <atomic>

/** Per-worker reservation, valid even after the caller takes its cancelled completion. */
struct FCustomNavRunningQuery
{
	uint64 Id = 0;
	int64 ReservedBytes = 0;
	std::atomic<bool> bIsCancelled{false};
};
