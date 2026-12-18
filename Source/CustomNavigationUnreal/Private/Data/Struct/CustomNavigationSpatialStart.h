// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
THIRD_PARTY_INCLUDES_END

/** A point on the navmesh where a spatial query starts or a projection lands, in the Recast frame. */
struct FCustomNavSpatialStart
{
	CustomNavRecast::dtPolyRef Ref = 0;
	/** Point on Ref that Detour searches from. */
	FVector3f Point = FVector3f::ZeroVector;
	/** Exact point on Ref; equals Point unless a projection found a surface Point could not represent. */
	FVector PrecisePoint = FVector::ZeroVector;
};
