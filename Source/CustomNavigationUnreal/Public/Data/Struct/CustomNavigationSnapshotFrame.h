// Created by Stalker7274

#pragma once

/**
 * INTERNAL: exported only for automation tests. Not a stable API.
 */

#include "CoreMinimal.h"

/** Placement of one snapshot in UE world space: coordinate origin, output footprint, voxel grid and geometry clip box. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavSnapshotFrame
{
	/** Origin of Recast local space. All tiles of a region share the region centre. */
	FVector Origin = FVector::ZeroVector;
	/** Footprint the output belongs to: the region, or a tile's core bounds. */
	FBox WorldBounds = FBox(ForceInit);
	/** Voxel grid: the region, or a tile's input bounds (core plus border). */
	FBox RasterBounds = FBox(ForceInit);
	/** Geometry outside it is clipped away before rasterization. */
	FBox ClipBounds = FBox(ForceInit);
};
