// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMeshQuery.h"
THIRD_PARTY_INCLUDES_END

/** What every step of one spatial query reads. Positions are in the Recast frame of the navmesh. */
struct FCustomNavSpatialContext
{
	/** Query attached to the searched navmesh. */
	const CustomNavRecast::dtNavMeshQuery* Query = nullptr;
	/** Accepts walkable polygons whose area the request's filter does not exclude. */
	CustomNavRecast::dtQueryFilter Filter;
	/** World position of the navmesh's Recast frame origin. */
	FVector Origin = FVector::ZeroVector;
	/** Revision of the searched mesh, for the polygon references of the result. */
	uint64 Revision = 0;
};
