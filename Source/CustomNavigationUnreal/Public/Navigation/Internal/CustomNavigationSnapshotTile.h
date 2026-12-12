// Created by Stalker7274

#pragma once

/**
 * INTERNAL: exported only for automation tests. Not a stable API.
 */

#include "CoreMinimal.h"

/** Tile part of a tiled build's snapshot: what the worker needs beyond a single-region build. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavSnapshotTile
{
	/** Recast border on every horizontal side of the raster grid [cells]; 0 for a single-region build. */
	int32 BorderCells = 0;
	/** Detour polygon capacity of the tile (FCustomNavTileGrid::GetMaxPolysPerTile). */
	int32 MaxPolys = 0;
	/**
	 * Core footprint in Recast local space. Detour gets these bounds instead of the polygon mesh's, which went through
	 * more float steps, so the vertices of neighbouring tiles meet at the seam.
	 */
	FVector3f CoreBoundsMin = FVector3f::ZeroVector;
	FVector3f CoreBoundsMax = FVector3f::ZeroVector;
};
