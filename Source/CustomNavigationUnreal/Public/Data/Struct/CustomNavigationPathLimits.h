// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/**
 * Work and buffer limits of one path query. A route that does not fit fails with QueryLimitExceeded instead of being
 * cut short, so a caller never mistakes a truncated route for a complete one.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavPathLimits
{
	static constexpr int32 DefaultMaxSearchNodes = 2048;
	static constexpr int32 DefaultMaxCorridorPolygons = 256;
	static constexpr int32 DefaultMaxWaypoints = 256;
	/** Detour sizes its node hash as MaxSearchNodes / 4, which must not be zero. */
	static constexpr int32 MinSearchNodes = 4;
	/** Detour indexes search nodes with 16 bits. */
	static constexpr int32 MaxSearchNodesLimit = 65535;
	/** Upper bound of the corridor and waypoint buffers, so a typo cannot allocate gigabytes. */
	static constexpr int32 MaxBufferEntries = 65535;

	/** Nodes the A* search may visit. */
	int32 MaxSearchNodes = DefaultMaxSearchNodes;
	/** Polygons the corridor from start to goal may cross. */
	int32 MaxCorridorPolygons = DefaultMaxCorridorPolygons;
	/** Waypoints the route may have, start and end included. */
	int32 MaxWaypoints = DefaultMaxWaypoints;

	[[nodiscard]] bool IsValid() const;
};
