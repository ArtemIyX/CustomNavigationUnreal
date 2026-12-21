// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationTileResidency.h"
#include "Data/Enums/CustomNavigationRegionMode.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"
#include "Data/Struct/CustomNavigationRegionRequest.h"

/** Input of FCustomNavRuntime::SubmitRegion: builds a region from scratch, replacing one with the same key. */
struct FCustomNavRegionBuildRequest
{
	/**
	 * Key, bounds and settings. The runtime always builds tiles and ignores bBuildTiles, so the bounds must hold a whole
	 * number of tiles of TileSizeCells.
	 */
	FCustomNavRegionRequest Region;
	/**
	 * Names the frame the coordinates are in; the caller changes it when its world origin moves. Queries and updates must
	 * name the same frame. A region submitted in another frame replaces the old one and ends its outstanding work.
	 */
	uint64 CoordinateFrame = 0;
	/**
	 * All geometry of the region. The runtime shares the chunks, so they must never change after the submission, not even
	 * once the build ended: a later update that passes the same chunk relies on what was read before. Changed geometry
	 * needs a new chunk. Must be empty for a CallerDriven or Streaming region, which takes geometry per tile.
	 */
	TArray<FCustomNavGeometryChunkPtr> Geometry;
	/**
	 * AllTiles builds every tile from Geometry and takes SubmitUpdate. CallerDriven starts with no resident tile and
	 * publishes a navmesh without tiles; FCustomNavRuntime::SubmitTileResidency then loads tiles and supplies geometry.
	 */
	ECustomNavTileResidency Residency = ECustomNavTileResidency::AllTiles;

	/**
	 * Full uses Residency to select whole-region or caller-driven updates. Streaming requires the default AllTiles
	 * residency setting and sets up the grid with every tile unloaded; the submission completes as NoGeometry and
	 * the tile load, update and unload requests fill the grid.
	 */
	ECustomNavRegionMode Mode = ECustomNavRegionMode::Full;
};
