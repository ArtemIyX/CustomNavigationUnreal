// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationBuildStatus.h"
#include "Data/Struct/CustomNavigationDiagnostics.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"
#include "Data/Struct/CustomNavigationTileKey.h"

/**
 * Terminal result of one tile load, update, unload or geometry request. Holds no mesh; see
 * FCustomNavRuntime::GetCurrentMesh.
 */
struct FCustomNavTileCompletion
{
	FCustomNavRequestHandle Handle;
	FCustomNavTileKey Key;
	/** Generation of the tile the request was accepted for; zero for a geometry request. */
	uint64 Generation = 0;
	/** Geometry requests: input revision the request gave the coordinate, or found when it changed nothing. */
	uint64 InputRevision = 0;
	/**
	 * Revision of the publication that carries the change: the revision of the region mesh, also when the region was left
	 * without a walkable tile. Zero when nothing was published for the request, including an unload of an unloaded tile
	 * that completed while the region was building.
	 */
	uint64 Revision = 0;
	/**
	 * Success, NoGeometry or NoWalkableSurface once the change is published, Superseded when a later request for the tile
	 * or a new submission of the region replaced it, Cancelled after a cancel, a removal or a shutdown, otherwise the
	 * failure of the region's build. MissingInput for a tile whose declared input is incomplete; Diagnostics name what is
	 * missing.
	 */
	ECustomNavBuildStatus Status = ECustomNavBuildStatus::None;
	FCustomNavDiagnostics Diagnostics;
};
