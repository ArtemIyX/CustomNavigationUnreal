// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include <atomic>

/** Byte counter with a fixed ceiling. Thread-safe: geometry is released by whichever thread drops the last reference. */
class FCustomNavMemoryBudget
{
public:
	using FByteCount = int64;

	explicit FCustomNavMemoryBudget(FByteCount InLimit);

	FCustomNavMemoryBudget(const FCustomNavMemoryBudget&) = delete;
	FCustomNavMemoryBudget& operator=(const FCustomNavMemoryBudget&) = delete;

	/** Reserves Bytes unless that would exceed the limit; then nothing changes. */
	[[nodiscard]] bool TryReserve(FByteCount Bytes);
	void Release(FByteCount Bytes);

	/** False when Bytes exceeds the limit even with nothing else reserved. */
	[[nodiscard]] bool CanEverFit(FByteCount Bytes) const { return Bytes <= Limit; }
	[[nodiscard]] FByteCount GetReserved() const { return Reserved.load(std::memory_order_relaxed); }

private:
	const FByteCount Limit;
	std::atomic<FByteCount> Reserved{0};
};

using FCustomNavMemoryBudgetRef = TSharedRef<FCustomNavMemoryBudget, ESPMode::ThreadSafe>;
