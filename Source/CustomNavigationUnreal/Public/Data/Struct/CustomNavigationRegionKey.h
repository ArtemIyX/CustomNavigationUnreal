// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/** Identifies one region build: which volume and which agent profile. Not an actor id. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavRegionKey
{
	FName RegionId;
	FName AgentProfile;

	FCustomNavRegionKey() = default;
	FCustomNavRegionKey(FName InRegionId, FName InAgentProfile = NAME_None) : RegionId(InRegionId), AgentProfile(InAgentProfile) {}

	bool operator==(const FCustomNavRegionKey& Other) const { return RegionId == Other.RegionId && AgentProfile == Other.AgentProfile; }
	bool operator!=(const FCustomNavRegionKey& Other) const { return !(*this == Other); }
	friend uint32 GetTypeHash(const FCustomNavRegionKey& Key) { return HashCombine(GetTypeHash(Key.RegionId), GetTypeHash(Key.AgentProfile)); }
	FString ToString() const { return FString::Printf(TEXT("%s/%s"), *RegionId.ToString(), *AgentProfile.ToString()); }
};
