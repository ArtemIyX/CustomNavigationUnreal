// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
THIRD_PARTY_INCLUDES_END

/** One end of a path query in the Recast frame of the navmesh. */
struct FCustomNavPathEndpoint
{
	/** Requested position. */
	FVector Requested = FVector::ZeroVector;
	/** Nearest point on the navmesh, valid once Ref is set. */
	FVector PreciseProjected = FVector::ZeroVector;
	/** Float routing anchor on the same polygon. */
	FVector3f Projected = FVector3f::ZeroVector;
	/** Polygon Projected lies on; 0 while the endpoint is not projected or off the navmesh. */
	CustomNavRecast::dtPolyRef Ref = 0;
};
