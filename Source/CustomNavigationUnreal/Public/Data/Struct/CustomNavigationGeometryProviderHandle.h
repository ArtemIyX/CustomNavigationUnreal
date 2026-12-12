// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/** Opaque registration id returned by RegisterGeometryProvider. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavGeometryProviderHandle
{
	uint64 Id = 0;

	bool IsValid() const { return Id != 0; }
	void Reset() { Id = 0; }
	bool operator==(const FCustomNavGeometryProviderHandle& Other) const { return Id == Other.Id; }
	friend uint32 GetTypeHash(const FCustomNavGeometryProviderHandle& Handle) { return GetTypeHash(Handle.Id); }
};
