// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"
#include "Data/Struct/CustomNavigationRegionKey.h"

/** Input of FCustomNavRuntime::SubmitUpdate: rebuilds the tiles of an existing region that a change touches. */
struct FCustomNavRegionUpdateRequest
{
	FCustomNavRegionKey Key;
	/** Must match the frame the region was submitted in. */
	uint64 CoordinateFrame = 0;
	/**
	 * All geometry of the region after the change, not only what changed. Share the unchanged chunks with the previous
	 * submission and pass a new chunk for what changed. Splitting geometry into pieces of about a tile keeps a rebuild
	 * from reading the whole region.
	 */
	TArray<FCustomNavGeometryChunkPtr> Geometry;
	/**
	 * Old and new bounds of everything that changed since the last accepted submission [cm]. At least one box; each must
	 * be finite with Min <= Max. A change outside these boxes stays out of the mesh until something else dirties its tile.
	 */
	TArray<FBox> DirtyBounds;
	/**
	 * Revision of the accepted submission this snapshot was based on. Supply it when snapshots can outlive another
	 * update's submission. If unset, the runtime still rejects changes that occur while preparing this update.
	 */
	TOptional<uint64> ExpectedRevision;
};
