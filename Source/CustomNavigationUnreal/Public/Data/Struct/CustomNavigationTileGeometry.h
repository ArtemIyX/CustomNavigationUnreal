// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"

/** Input geometry of one tile coordinate of a caller-driven region (FCustomNavTileResidencyRequest::SetGeometry). */
struct FCustomNavTileGeometry
{
	/** Tile coordinate in the region grid; (0, 0) is the tile at the region's minimum X and Y. */
	FIntPoint Coord = FIntPoint::ZeroValue;
	/**
	 * Every chunk of the coordinate, replacing what it had before. Empty means the coordinate is known to hold nothing,
	 * which differs from a coordinate without input. The chunks must never change after the submission, as for
	 * FCustomNavRegionBuildRequest::Geometry.
	 */
	TArray<FCustomNavGeometryChunkPtr> Geometry;
};
