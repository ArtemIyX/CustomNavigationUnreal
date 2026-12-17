// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/**
 * Areas a spatial query of FCustomNavRuntime may use. A polygon of an excluded area is treated as if it were not on the
 * navmesh: projection skips it, a raycast stops at its edge and a reachability search does not enter it. Tile seams make
 * no difference.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavAreaFilter
{
	using FAreaMask = uint64;
	using FAreaId = uint8;

	/** Bit i excludes area id i (see CustomNavigation::Area). Zero uses every walkable area. */
	FAreaMask ExcludedAreas = 0;

	/** Excludes one area id, at most CustomNavigation::Area::Max. */
	void ExcludeArea(FAreaId Area);
	[[nodiscard]] bool IsAreaExcluded(FAreaId Area) const;
};
