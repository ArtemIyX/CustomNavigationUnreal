// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationRuntimeRegion.h"

/**
 * Objects a call removed from the runtime state. Declare it before the scope lock: their memory, possibly hundreds of
 * megabytes, is then freed after the lock is released and never makes another thread wait.
 */
struct FCustomNavReleasedData
{
	TArray<FCustomNavRuntimeRegion> Regions;
	TArray<FCustomNavRegionBuildPtr> Builds;
	TArray<FCustomNavRegionMeshPtr> Meshes;
	TArray<FCustomNavGeometryLeasePtr> Geometry;
	TArray<FCustomNavCoordinateInputMapPtr> Inputs;
	TArray<FCustomNavResidentTileMapPtr> ResidentTiles;
	TArray<FCustomNavTileContributionMapPtr> Contributions;
};
