// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationPathLimits.h"

/**
 * Work and output limits of one reachability search, capped independently. Reaching either one ends the search with
 * the polygons it has proven and names the limit in the result's Truncation.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavReachabilityLimits
{
	static constexpr int32 DefaultMaxSearchNodes = FCustomNavPathLimits::DefaultMaxSearchNodes;
	static constexpr int32 DefaultMaxPolygons = 256;
	static constexpr int32 MinSearchNodes = FCustomNavPathLimits::MinSearchNodes;
	static constexpr int32 MaxSearchNodesLimit = FCustomNavPathLimits::MaxSearchNodesLimit;
	/** Upper bound of MaxPolygons, so a typo cannot allocate gigabytes. */
	static constexpr int32 MaxPolygonsLimit = FCustomNavPathLimits::MaxBufferEntries;

	/** Portal-entry states the search may discover, returned or not; MinSearchNodes..MaxSearchNodesLimit. */
	int32 MaxSearchNodes = DefaultMaxSearchNodes;
	/** Polygons the result may hold; 1..MaxPolygonsLimit. */
	int32 MaxPolygons = DefaultMaxPolygons;

	[[nodiscard]] bool IsValid() const;
};
