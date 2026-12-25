// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationTileContributor.h"

/** One tile of a tiled region mesh (FCustomNavRegionMesh::Tiles). Plain data. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavTileInfo
{
	/** Tile coordinates in the region grid; (0, 0) is the tile at the region's minimum X and Y. */
	FIntPoint Coord = FIntPoint::ZeroValue;
	/** Output footprint of the tile in world space [cm]; Z spans the region. */
	FBox CoreBounds = FBox(ForceInit);
	/** Desired revision of the batch that baked this tile's data. */
	uint64 SourceRevision = 0;
	/**
	 * Caller-driven regions: revision of the submission that made the tile resident. A tile that is unloaded and loaded
	 * again gets a new, higher one. 0 for other regions.
	 */
	uint64 Generation = 0;
	/**
	 * Caller-driven regions: the latest revision at which the input of a coordinate this tile reads was set. 0 for other
	 * regions.
	 */
	uint64 InputRevision = 0;
	/**
	 * Caller-driven regions, and tiles of streaming regions baked from declared geometry: every coordinate the bake
	 * depended on, in grid order, with the revision it was baked from. Empty for other tiles.
	 */
	TArray<FCustomNavTileContributor> InputContributors;
	/** Input collection and snapshot time of the tile when it was baked [ms]. */
	double CollectMs = 0.0;
	/** Worker build time of the tile when it was baked [ms]; 0 when collection found no geometry. */
	double BakeMs = 0.0;
	/** Triangles collected for the tile's input bounds when it was baked. */
	int32 NumInputTriangles = 0;
	/** Walkable polygons of the tile; 0 for an empty tile. */
	int32 NumPolygons = 0;
	/** Size of the serialized Detour tile data [bytes]. */
	int32 DataSize = 0;
	/** Baked by Recast in the batch that published this mesh; 0 when its cached data was reinstalled. */
	uint8 bRebuilt : 1 = 0;
};
