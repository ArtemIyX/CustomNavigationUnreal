// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
THIRD_PARTY_INCLUDES_END

/** Detour output buffers that FCustomNavSpatialQuery keeps from query to query. */
struct FCustomNavSpatialScratch
{
	TArray<CustomNavRecast::dtPolyRef> Polygons;
	TArray<float> Costs;
	TArray<FVector3f> Points;
};
