// Created by Stalker7274

#include "Runtime/CustomNavigationMemoryBudget.h"

FCustomNavMemoryBudget::FCustomNavMemoryBudget(const FByteCount InLimit)
	: Limit(InLimit)
{
}

bool FCustomNavMemoryBudget::TryReserve(const FByteCount Bytes)
{
	check(Bytes >= 0);
	FByteCount Current = Reserved.load(std::memory_order_relaxed);
	while (Bytes <= Limit - Current)
	{
		// Current is refreshed when another thread changed the counter in between.
		if (Reserved.compare_exchange_weak(Current, Current + Bytes, std::memory_order_relaxed))
		{
			return true;
		}
	}
	return false;
}

void FCustomNavMemoryBudget::Release(const FByteCount Bytes)
{
	const FByteCount Before = Reserved.fetch_sub(Bytes, std::memory_order_relaxed);
	check(Bytes >= 0 && Before >= Bytes);
}
