// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/CustomNavigationTypes.h"
#include "Data/Struct/CustomNavigationTileContributor.h"

/**
 * Result of one tile of a tiled region for one batch, kept by the region's owner: staged until its batch publishes, then
 * cached so the next publication can reinstall it without baking it again. Immutable once staged.
 */
struct FCustomNavTileOutput
{
	FIntPoint Coord = FIntPoint::ZeroValue;
	/** Success, or NoGeometry / NoWalkableSurface for an empty tile. */
	ECustomNavBuildStatus Status = ECustomNavBuildStatus::None;
	/** Desired revision of the region when the tile's geometry was collected. */
	uint64 SourceRevision = 0;
	/** Caller-driven and streaming regions: generation of the tile the result was baked for; 0 otherwise. */
	uint64 Generation = 0;
	/** Caller-driven and streaming regions: latest revision among the inputs the tile read; 0 otherwise. */
	uint64 InputRevision = 0;
	/** Streaming regions: the change that gave the tile its input, see FCustomNavTileTarget; 0 otherwise. */
	uint64 DesiredRevision = 0;
	/**
	 * Caller-driven regions and tiles baked from declared geometry: the coordinates the bake depended on, in grid order,
	 * and their revisions, missing ones included; empty otherwise.
	 */
	TArray<FCustomNavTileContributor> InputContributors;
	/** Tiles baked from declared geometry: latest revision of any declaration when InputContributors was collected. */
	uint64 CoverageRevision = 0;
	/** Serialized Detour tile; empty when the tile has no walkable polygons. Copied again for every candidate navmesh. */
	TArray<uint8> DetourData;
	/** Polygons and detail triangles of the tile in world space, for debug drawing. Null for an empty tile. */
	FCustomNavRegionMeshPtr DebugMesh;
	/** Collection, validation and build diagnostics of the tile. */
	FCustomNavDiagnostics Diagnostics;
	/** Input collection and snapshot time [ms]. */
	double CollectMs = 0.0;
	/** Worker Recast and Detour time [ms]; 0 when no worker ran. */
	double BakeMs = 0.0;
	int32 NumInputTriangles = 0;
	/** A provider that cannot report its changes contributed to the tile. */
	uint8 bIsDynamicUnsupported : 1 = 0;
	/** Recast ran for the tile; 0 when collection found no geometry. */
	uint8 bIsBaked : 1 = 0;

	bool IsEmpty() const { return DetourData.IsEmpty(); }
};

using FCustomNavTileOutputPtr = TSharedPtr<const FCustomNavTileOutput, ESPMode::ThreadSafe>;
