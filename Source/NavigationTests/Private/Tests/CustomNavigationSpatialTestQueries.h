// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationProjectionRequest.h"
#include "Data/Struct/CustomNavigationRaycastRequest.h"
#include "Data/Struct/CustomNavigationReachabilityRequest.h"

#if WITH_DEV_AUTOMATION_TESTS

/** One valid query of each spatial kind around tile (0, 0) of the region around Center, for the lifecycle tests. */
struct FCustomNavSpatialTestQueries
{
	static constexpr float Budget = 1000.f;

	FCustomNavSpatialTestQueries(const FCustomNavRegionKey& Key, const FVector& Center);

	FCustomNavProjectionRequest Projection;
	FCustomNavRaycastRequest Raycast;
	FCustomNavReachabilityRequest Reachability;
};

#endif
