// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

DECLARE_LOG_CATEGORY_EXTERN(LogCustomNavigation, Log, All);

/**
 * Area ids carried per triangle and per output polygon.
 * The values match Recast's area range: 0 = not walkable, 1..63 = walkable area ids.
 */
namespace CustomNavigation::Area
{
	/** Excludes a triangle from the navmesh (Recast RC_NULL_AREA). */
	inline constexpr uint8 Null = 0;
	/** Default walkable area (Recast RC_WALKABLE_AREA). */
	inline constexpr uint8 Walkable = 63;
	/** Highest valid area id. */
	inline constexpr uint8 Max = 63;
}

namespace CustomNavigation
{
	/** Largest agent radius in cells (ceil(AgentRadius / CellSize)). Recast stores twice the erosion distance in a byte. */
	inline constexpr int32 MaxErosionRadiusCells = 127;
	/**
	 * Largest agent height in cells (ceil(AgentHeight / CellHeight)). Recast clamps the free space above a compact span
	 * to a byte, so a taller agent never fits between two spans and erosion removes the whole walkable area.
	 */
	inline constexpr int32 MaxWalkableHeightCells = 255;
	/**
	 * Largest grid size along X or Y, in cells. Recast stores polygon vertex coordinates as unsigned 16-bit values,
	 * and a vertex on the far edge has the coordinate equal to the axis size; anything wider wraps around.
	 */
	inline constexpr int64 MaxGridAxisCells = 65535;
	/** Largest grid size (width * depth), in cells. Recast addresses grid columns with a signed 32-bit index. */
	inline constexpr int64 MaxGridTotalCells = MAX_int32;
	/** Largest number of walkable spans in one build. Recast stores the offset of a column's first span in 24 bits. */
	inline constexpr int64 MaxCompactSpans = 1ll << 24;
	/**
	 * Largest number of walkable spans stacked in one grid column. Recast stores the layer index of a neighbour span in
	 * 6 bits and reserves the value 63 for "not connected", so higher spans would lose their connections.
	 */
	inline constexpr int32 MaxColumnSpans = 63;
	/** Largest number of watershed regions. Recast treats region ids from 0x8000 as tile border and leaves them out of the mesh. */
	inline constexpr int32 MaxWatershedRegions = 32767;
}
