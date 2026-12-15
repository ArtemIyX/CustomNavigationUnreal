// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Templates/UniquePtr.h"
#include "Data/Struct/CustomNavigationDetourNavMeshDeleter.h"

namespace CustomNavRecast
{
class dtNavMesh;
}

/**
 * Read-only Detour navmesh of one region build: a single tile in the Recast frame of the build snapshot, or the tiles
 * of a tiled region in the region's shared Recast frame. Built on the build thread (single tile) or assembled by the
 * region's owner (tiled region: the game thread, or the builder thread of FCustomNavRuntime) and never changed once
 * published, so any thread may read it. Detour query objects keep per-search state, so each querying thread needs its own
 * (see FCustomNavPathQuery).
 */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavDetourMesh
{
public:
	using FPolyFlags = uint16;

	/** Set on every polygon with a walkable area; path queries only consider polygons with this flag. */
	static constexpr FPolyFlags WalkablePolyFlag = 1;

	using FNavMeshPtr = TUniquePtr<CustomNavRecast::dtNavMesh, FCustomNavDetourNavMeshDeleter>;

	/** Byte ceiling for the region's serialized tiles, matching the size stored for memory accounting. */
	static constexpr int32 MaxTileDataBytes = MAX_int32;

	/** Validates the tile data budget without allocating bytes. Leaves OutBytes unchanged on failure. */
	[[nodiscard]] static bool TryCalculateTileDataBytes(TConstArrayView<int32> TileSizes, int32& OutBytes);

	/**
	 * @param InNavMesh  Initialized navmesh that owns its tile data.
	 * @param InOrigin   World position of the Recast frame origin the tiles were built in.
	 * @param InDataSize Size of all tile data in bytes, for memory statistics.
	 */
	FCustomNavDetourMesh(FNavMeshPtr&& InNavMesh, const FVector& InOrigin, int32 InDataSize);
	~FCustomNavDetourMesh();

	FCustomNavDetourMesh(const FCustomNavDetourMesh&) = delete;
	FCustomNavDetourMesh& operator=(const FCustomNavDetourMesh&) = delete;

	[[nodiscard]] const CustomNavRecast::dtNavMesh& GetNavMesh() const;
	[[nodiscard]] const FVector& GetOrigin() const;
	[[nodiscard]] SIZE_T GetAllocatedSize() const;

private:
	/** dtNavMesh::init sizes its tile position lookup to a quarter of the tile count. */
	static constexpr int32 LookupTilesPerSlot = 4;

	FNavMeshPtr NavMesh;
	FVector Origin;
	int32 DataSize;
};
