// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationMeshAllocationSizes.h"

struct FCustomNavRegionMesh;
class FCustomNavDetourMesh;

/** A mesh that stopped being current. It counts against the retained limit while a reader still holds it. */
struct FCustomNavRetainedMesh
{
	TWeakPtr<const FCustomNavRegionMesh, ESPMode::ThreadSafe> Mesh;
	TWeakPtr<const FCustomNavDetourMesh, ESPMode::ThreadSafe> DetourMesh;
	FCustomNavMeshAllocationSizes Bytes;
};
