// Created by Stalker7274

#include "Query/CustomNavigationDetourMesh.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
THIRD_PARTY_INCLUDES_END

using namespace CustomNavRecast;

bool FCustomNavDetourMesh::TryCalculateTileDataBytes(TConstArrayView<int32> TileSizes, int32& OutBytes)
{
	int64 TotalBytes = 0;
	for (const int32 Size : TileSizes)
	{
		if (Size < 0)
		{
			return false;
		}
		TotalBytes += Size;
		if (TotalBytes > MaxTileDataBytes)
		{
			return false;
		}
	}
	OutBytes = static_cast<int32>(TotalBytes);
	return true;
}

FCustomNavDetourMesh::FCustomNavDetourMesh(FNavMeshPtr&& InNavMesh, const FVector& InOrigin, const int32 InDataSize)
	: NavMesh(MoveTemp(InNavMesh))
	, Origin(InOrigin)
	, DataSize(InDataSize)
{
	check(NavMesh.IsValid());
	check(DataSize >= 0);
}

FCustomNavDetourMesh::~FCustomNavDetourMesh() = default;

const dtNavMesh& FCustomNavDetourMesh::GetNavMesh() const
{
	return *NavMesh;
}

const FVector& FCustomNavDetourMesh::GetOrigin() const
{
	return Origin;
}

SIZE_T FCustomNavDetourMesh::GetAllocatedSize() const
{
	// On top of the tile data the navmesh allocates its tile table and a position lookup of a quarter of its size.
	const int32 MaxTiles = NavMesh->getMaxTiles();
	const int32 LookupSize = static_cast<int32>(
		FMath::RoundUpToPowerOfTwo(static_cast<uint32>(FMath::Max(1, MaxTiles / LookupTilesPerSlot))));
	return sizeof(dtNavMesh) + static_cast<SIZE_T>(MaxTiles) * sizeof(dtMeshTile)
		 + static_cast<SIZE_T>(LookupSize) * sizeof(dtMeshTile*) + static_cast<SIZE_T>(DataSize);
}
