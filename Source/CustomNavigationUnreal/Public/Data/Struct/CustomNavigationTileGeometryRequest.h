// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationTileGeometryOperation.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"
#include "Data/Struct/CustomNavigationTileKey.h"

/** Input of FCustomNavRuntime::SubmitTileGeometry: declares the geometry of one tile coordinate, loaded or not. */
struct FCustomNavTileGeometryRequest
{
	FCustomNavTileKey Key;
	ECustomNavTileGeometryOperation Operation = ECustomNavTileGeometryOperation::SetGeometry;
	/**
	 * Input revision the caller last saw for the coordinate, from FCustomNavSubmitResult::InputRevision or
	 * FCustomNavTileState::InputRevision; zero before the first declaration. Any other revision is StaleRevision.
	 */
	uint64 ExpectedInputRevision = 0;
	/**
	 * SetGeometry only: the complete contribution of the coordinate, with indexed geometry or solid volumes. It may reach beyond the
	 * tile; every tile it reaches reads it. The runtime shares the chunks, so they must never change after the
	 * submission. The caller may drop its references as soon as the submission returns.
	 */
	TArray<FCustomNavGeometryChunkPtr> Geometry;
};
