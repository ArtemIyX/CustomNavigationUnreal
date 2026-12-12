// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include <atomic>

/** Thread-safe cooperative cancellation flag shared by the coordinator and one job. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavCancellation
{
	std::atomic<bool> bCancelled{false};

	void Cancel() { bCancelled.store(true, std::memory_order_relaxed); }
	bool IsCancelled() const { return bCancelled.load(std::memory_order_relaxed); }
};

using FCustomNavCancellationRef = TSharedRef<FCustomNavCancellation, ESPMode::ThreadSafe>;
