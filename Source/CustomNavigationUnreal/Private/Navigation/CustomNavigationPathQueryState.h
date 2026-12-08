// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationPathEndpoint.h"
#include "Navigation/CustomNavigationPathLimits.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
#include "Detour/DetourNavMeshQuery.h"
THIRD_PARTY_INCLUDES_END

/** Working data of one FCustomNavPathQuery::FindPath call. Positions are in the Recast frame of the navmesh. */
struct FCustomNavPathQueryState
{
	/** Query initialized on the searched navmesh. */
	const CustomNavRecast::dtNavMeshQuery* Query = nullptr;
	const CustomNavRecast::dtMeshTile* Tile = nullptr;
	/** Accepts walkable polygons only. */
	CustomNavRecast::dtQueryFilter Filter;
	/** World position of the navmesh's Recast frame origin, for converting the route back. */
	FVector Origin = FVector::ZeroVector;
	FCustomNavPathLimits Limits;
	/** Projection half extents. */
	FVector Extent = FVector::ZeroVector;
	FCustomNavPathEndpoint Start;
	FCustomNavPathEndpoint Goal;
	/** Polygons from the start polygon to the last one reached. */
	TArray<CustomNavRecast::dtPolyRef> Corridor;
	/** Where the route ends: the projected goal, or the closest reachable point to it for a partial route. */
	FVector3f RouteEnd = FVector3f::ZeroVector;
	/** The corridor stops short of the goal polygon because the goal cannot be reached. */
	uint8 bIsPartial : 1 = false;
};
