// Created by Stalker7274

#pragma once

/**
 * INTERNAL: exported only for automation tests. Not a stable API.
 */

#include "CoreMinimal.h"

/** How FCustomNavSolidTopMarker::MarkSurfaces widens the inside of a convex solid per column. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavVolumeMarkRange
{
	/** Distance the bottom is lowered by [cm], so the floor the solid rests on is caught despite rasterization rounding. */
	float BottomPadding = 0.f;
	/** Distance added to the top [cm]: positive removes the top surface too, negative keeps it walkable. */
	float TopOffset = 0.f;
	/** Marks every cell the footprint overlaps with positive area; otherwise only the cells whose centre it holds. */
	uint8 bCoverPartialCells : 1 = false;
};
