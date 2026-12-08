// Created by Stalker7274

#include "Navigation/Internal/CustomNavigationDetourMesh.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
THIRD_PARTY_INCLUDES_END

using namespace CustomNavRecast;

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
	// The navmesh allocates its tile table and lookup for the single tile on top of the tile data.
	return sizeof(dtNavMesh) + sizeof(dtMeshTile) + static_cast<SIZE_T>(DataSize);
}
