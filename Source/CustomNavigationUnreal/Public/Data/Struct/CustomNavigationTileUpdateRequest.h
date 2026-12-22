// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationTileInputSource.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"
#include "Data/Struct/CustomNavigationTileKey.h"

/** Input of FCustomNavRuntime::SubmitTileUpdate: replaces the input of one loaded tile and bakes the tile again. */
struct FCustomNavTileUpdateRequest
{
	FCustomNavTileKey Key;
	/** Generation of the loaded tile, from the accepted load. Another generation of the same tile is StaleRevision. */
	uint64 ExpectedGeneration = 0;
	/**
	 * May differ from the source the tile was loaded with. See FCustomNavTileLoadRequest::Source; an update from Registry
	 * to Registry is a duplicate.
	 */
	ECustomNavTileInputSource Source = ECustomNavTileInputSource::Request;
	/** The caller's version of Geometry. The same revision as the tile's current input makes the update a duplicate. */
	uint64 InputRevision = 0;
	/** Replaces the tile's input completely; see FCustomNavTileLoadRequest::Geometry. */
	TArray<FCustomNavGeometryChunkPtr> Geometry;
};
