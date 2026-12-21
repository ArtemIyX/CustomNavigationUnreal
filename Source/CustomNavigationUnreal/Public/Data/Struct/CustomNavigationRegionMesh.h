// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationBuildSettings.h"
#include "Data/Struct/CustomNavigationRegionKey.h"
#include "Data/Struct/CustomNavigationTileInfo.h"

class FCustomNavDetourMesh;

/** Read-only Detour navmesh of one build; see Query/CustomNavigationDetourMesh.h. */
using FCustomNavDetourMeshPtr = TSharedPtr<const FCustomNavDetourMesh, ESPMode::ThreadSafe>;

/**
 * Immutable navmesh result in Unreal world space (centimeters, Z up).
 * Published as TSharedPtr<const FCustomNavRegionMesh, ESPMode::ThreadSafe>; a holder keeps it alive
 * even after the region is rebuilt or the world is destroyed. It holds no UObject pointers, and the Detour navmesh
 * is kept behind an opaque shared pointer, so including this header never pulls in Recast or Detour.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavRegionMesh
{
	FCustomNavRegionKey Key;
	/** Desired revision this mesh was built for. */
	uint64 Revision = 0;
	/** Build volume of the request. */
	FBox WorldBounds = FBox(ForceInit);
	/** Bounds of the produced polygons. */
	FBox MeshBounds = FBox(ForceInit);

	/** Polygon vertices, world space. Positions are quantized to the voxel grid (CellSize / CellHeight). */
	TArray<FVector> PolyVertices;
	/** Concatenated vertex indices of all polygons; polygon i uses PolyIndices[PolyOffsets[i] .. PolyOffsets[i+1]-1]. */
	TArray<int32> PolyIndices;
	/** Size NumPolygons() + 1. */
	TArray<int32> PolyOffsets;
	/** Area id per polygon (see CustomNavigation::Area). */
	TArray<uint8> PolyAreas;
	/** Recast region id per polygon (connected-area grouping, useful for debug colours). */
	TArray<uint16> PolyRegions;

	/** Detail mesh vertices, world space (exact heights). Empty when the detail mesh is disabled. */
	TArray<FVector> DetailVertices;
	/** Detail triangles, 3 indices into DetailVertices each, wound so the normal points up (+Z). */
	TArray<int32> DetailTriangles;
	/** Polygon index for each detail triangle. */
	TArray<int32> DetailTrianglePolys;

	/** Recast stage timings in milliseconds, keyed by stage name. */
	TMap<FName, double> StageTimingsMs;

	/** Detour navmesh built from the same polygons, used by path queries. Set on every successful build. */
	FCustomNavDetourMeshPtr DetourMesh;

	/**
	 * Tiled builds only: one entry per tile of the navmesh, in grid order, empty tiles included. That is every tile of the
	 * grid, or only the resident ones of a caller-driven region. Polygons and detail triangles above are the tiles'
	 * meshes concatenated in the same order. Empty for a single-region build.
	 */
	TArray<FCustomNavTileInfo> Tiles;
	/** Tiled builds only: tiles of the grid along X and Y; zero for a single-region build. */
	FIntPoint TileGridSize = FIntPoint::ZeroValue;
	/** Tiled builds only: width of one tile [cm]. Tile (0, 0) starts at the minimum X and Y of WorldBounds. */
	double TileSize = 0.0;

	int32 NumPolygons() const { return FMath::Max(0, PolyOffsets.Num() - 1); }
	int32 NumPolygonVerts(int32 PolyIndex) const { return PolyOffsets[PolyIndex + 1] - PolyOffsets[PolyIndex]; }
	/** Sum of polygon areas projected on XY [cm^2]. */
	double ComputeProjectedArea() const;
	/** Tiles baked by Recast for this publication; the others were reinstalled from cached data. */
	int32 NumRebuiltTiles() const;
	/** The tile of the navmesh at Coord, or nullptr when the grid has no such tile or the tile is not resident. */
	[[nodiscard]] const FCustomNavTileInfo* FindTile(const FIntPoint& Coord) const;
	/** True when Box overlaps, seen from above, a tile of the grid that is not part of this navmesh. */
	[[nodiscard]] bool ReachesUnloadedTile(const FBox& Box) const;
	SIZE_T GetAllocatedSize() const;
};

using FCustomNavRegionMeshPtr = TSharedPtr<const FCustomNavRegionMesh, ESPMode::ThreadSafe>;
