// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

struct FCustomNavBuildSettings;
struct FCustomNavSnapshotTile;

namespace CustomNavRecast
{
struct rcPolyMesh;
struct rcPolyMeshDetail;
}

/** What FCustomNavDetourMeshBuilder needs from a Recast build. The pointed-to objects must outlive the call. */
struct FCustomNavDetourMeshInput
{
	/** Polygon mesh with its adjacency; required. */
	const CustomNavRecast::rcPolyMesh* PolyMesh = nullptr;
	/** Detail mesh, or nullptr when it is disabled: Detour then triangulates the polygons itself. */
	const CustomNavRecast::rcPolyMeshDetail* DetailMesh = nullptr;
	/** Settings of the build, for the agent dimensions stored in the tile; required. */
	const FCustomNavBuildSettings* Settings = nullptr;
	/** World position of the Recast frame origin (the snapshot's WorldOrigin). */
	FVector Origin = FVector::ZeroVector;
	/** Tile of a tiled region (snapshot's Tile), or nullptr for a single-region build. */
	const FCustomNavSnapshotTile* Tile = nullptr;
	/** Detour tile coordinates; used only with Tile. */
	FIntPoint TileCoord = FIntPoint::ZeroValue;
};
