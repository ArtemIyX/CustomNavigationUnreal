// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationTileInputSource.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"
#include "Data/Struct/CustomNavigationTileKey.h"

/** Input of FCustomNavRuntime::SubmitTileLoad: makes one unloaded tile of a streaming region part of its navmesh. */
struct FCustomNavTileLoadRequest
{
	FCustomNavTileKey Key;
	/** Registry bakes the tile from declared geometry: Geometry must be empty then, and InputRevision is ignored. */
	ECustomNavTileInputSource Source = ECustomNavTileInputSource::Request;
	/**
	 * The caller's version of Geometry. A load of a tile that is loaded already with the same revision is a duplicate: it
	 * shares the publication of the first one. With another revision it is refused; change the input with an update.
	 */
	uint64 InputRevision = 0;
	/**
	 * Everything the bake of the tile reads: all geometry that reaches its input bounds, the tile plus a border into its
	 * neighbours, including geometry that also belongs to them. The runtime shares the chunks, so they must never change
	 * after the submission. The caller may drop its references as soon as the submission returns.
	 */
	TArray<FCustomNavGeometryChunkPtr> Geometry;
};
