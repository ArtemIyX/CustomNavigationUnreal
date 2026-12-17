// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/**
 * Names one accepted submission of FCustomNavRuntime, a region build or a query of any kind. Ids are unique in the process and
 * never reused, so a stale handle matches nothing. The handle owns nothing: dropping it leaves the result uncollected,
 * and an uncollected result keeps its share of the runtime's limits.
 */
struct FCustomNavRequestHandle
{
	using FId = uint64;

	static constexpr FId InvalidId = 0;

	FId Id = InvalidId;

	[[nodiscard]] bool IsValid() const { return Id != InvalidId; }
	bool operator==(const FCustomNavRequestHandle& Other) const { return Id == Other.Id; }
	friend uint32 GetTypeHash(const FCustomNavRequestHandle& Handle) { return GetTypeHash(Handle.Id); }
};
