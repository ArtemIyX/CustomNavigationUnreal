// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Templates/UniquePtr.h"
#include "Navigation/Internal/CustomNavigationDetourNavMeshDeleter.h"

namespace CustomNavRecast
{
class dtNavMesh;
}

/**
 * Read-only Detour navmesh of one region build: a single tile in the Recast frame of the build snapshot.
 * Built on the build thread and never changed once published, so any thread may read it. Detour query objects keep
 * per-search state, so each querying thread needs its own (see FCustomNavPathQuery).
 */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavDetourMesh
{
public:
	using FPolyFlags = uint16;

	/** Set on every polygon with a walkable area; path queries only consider polygons with this flag. */
	static constexpr FPolyFlags WalkablePolyFlag = 1;

	using FNavMeshPtr = TUniquePtr<CustomNavRecast::dtNavMesh, FCustomNavDetourNavMeshDeleter>;

	/**
	 * @param InNavMesh  Initialized navmesh that owns its tile data.
	 * @param InOrigin   World position of the Recast frame origin the tile was built in.
	 * @param InDataSize Size of the tile data in bytes, for memory statistics.
	 */
	FCustomNavDetourMesh(FNavMeshPtr&& InNavMesh, const FVector& InOrigin, int32 InDataSize);
	~FCustomNavDetourMesh();

	FCustomNavDetourMesh(const FCustomNavDetourMesh&) = delete;
	FCustomNavDetourMesh& operator=(const FCustomNavDetourMesh&) = delete;

	[[nodiscard]] const CustomNavRecast::dtNavMesh& GetNavMesh() const;
	[[nodiscard]] const FVector& GetOrigin() const;
	[[nodiscard]] SIZE_T GetAllocatedSize() const;

private:
	FNavMeshPtr NavMesh;
	FVector Origin;
	int32 DataSize;
};
