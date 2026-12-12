// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/**
 * Identity of one piece of source geometry.
 *
 * Two providers that can see the same real object MUST produce the same key for it, otherwise the
 * duplicate cannot be detected. Use a shared Domain per kind of source (e.g. "StaticMeshComponent")
 * and a stable ObjectId inside that domain (e.g. a hash of the component path); PartId separates
 * non-overlapping parts of one object.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavSourceKey
{
	FName Domain;
	uint64 ObjectId = 0;
	uint32 PartId = 0;

	FCustomNavSourceKey() = default;
	FCustomNavSourceKey(FName InDomain, uint64 InObjectId, uint32 InPartId = 0) : Domain(InDomain), ObjectId(InObjectId), PartId(InPartId) {}

	bool operator==(const FCustomNavSourceKey& Other) const { return Domain == Other.Domain && ObjectId == Other.ObjectId && PartId == Other.PartId; }
	friend uint32 GetTypeHash(const FCustomNavSourceKey& Key)
	{
		return HashCombine(HashCombine(GetTypeHash(Key.Domain), GetTypeHash(Key.ObjectId)), GetTypeHash(Key.PartId));
	}
	FString ToString() const { return FString::Printf(TEXT("%s:%llu:%u"), *Domain.ToString(), ObjectId, PartId); }
};
