// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Runtime/CustomNavigationGeometryLease.h"

/** A loaded tile of a streaming region as the builder knows it. Used by the builder thread only. */
struct FCustomNavBuilderTile
{
	uint64 Generation = 0;
	uint64 InputRevision = 0;
	FCustomNavGeometryLeasePtr Geometry;
	/** The tile index of Geometry was built for the region grid. */
	uint8 bIsIndexed : 1 = 0;
};
