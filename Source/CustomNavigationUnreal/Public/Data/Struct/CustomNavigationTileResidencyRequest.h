// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationRegionKey.h"
#include "Data/Struct/CustomNavigationTileGeometry.h"

/**
 * Input of FCustomNavRuntime::SubmitTileResidency: one atomic change of a caller-driven region. The input geometry of a
 * coordinate and the residency of its tile are separate: a coordinate can supply geometry to the padded input of its
 * neighbours without being queryable itself. The whole change is published as one revision.
 *
 * A resident tile reads the geometry of its own coordinate and of every coordinate whose core its padded input reaches
 * (the neighbours around it). All of them must have input, possibly empty, or the request is refused with MissingInput.
 */
struct FCustomNavTileResidencyRequest
{
	FCustomNavRegionKey Key;
	/** Must match the frame the region was submitted in. */
	uint64 CoordinateFrame = 0;
	/** Coordinates whose geometry is set or replaced. A coordinate may appear once. */
	TArray<FCustomNavTileGeometry> SetGeometry;
	/** Coordinates whose geometry the runtime forgets, so they have no input any more. Unknown ones are ignored. */
	TArray<FIntPoint> RemoveGeometry;
	/** Tiles that become queryable. Tiles that are resident already keep their generation. */
	TArray<FIntPoint> LoadTiles;
	/** Tiles that leave the navmesh, with every connection to their neighbours. Tiles that are not resident are ignored. */
	TArray<FIntPoint> UnloadTiles;
	/** Revision of the accepted submission this change was based on; when set, a region at another one is StaleRevision. */
	TOptional<uint64> ExpectedRevision;
};
