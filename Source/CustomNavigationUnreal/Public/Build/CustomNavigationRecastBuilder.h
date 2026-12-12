// Created by Stalker7274

#pragma once

/**
 * INTERNAL: exported only for automation tests. Not a stable API.
 * The header contains no Recast types; Recast is used only in the .cpp.
 */

#include "Data/Struct/CustomNavigationBuildResult.h"
#include "Data/Struct/CustomNavigationCancellation.h"
#include "Build/CustomNavigationSnapshot.h"

/**
 * Runs the Recast solo-mesh pipeline on a snapshot:
 * heightfield -> slope classification + areas -> rasterize -> filters -> compact heightfield -> erode ->
 * distance field -> watershed regions -> contours -> poly mesh -> (detail mesh) -> copy to FCustomNavRegionMesh.
 *
 * Pure function: touches only the snapshot, its own Recast allocations and a per-build rcContext.
 * Safe to call from any thread, and concurrently with other builds (no global Recast state is changed).
 * Cancellation is checked between stages, and once per row of cells while solid tops are marked, since that pass can
 * cover the whole grid; any other stage runs to its end once started.
 */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavRecastBuilder
{
public:
	static FCustomNavBuildResult Build(const FCustomNavBuildSnapshot& Snapshot, const FCustomNavCancellation* Cancellation = nullptr);
};
