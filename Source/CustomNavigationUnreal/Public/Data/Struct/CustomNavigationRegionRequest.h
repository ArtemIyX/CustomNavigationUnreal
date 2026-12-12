// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationBuildSettings.h"
#include "Data/Struct/CustomNavigationRegionKey.h"

/** A region build request passed to UCustomNavigationWorldSubsystem::RequestRegionBuild. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavRegionRequest
{
	FCustomNavRegionKey Key;
	/** World-space build volume [cm]. Geometry outside it is clipped by the voxelizer. */
	FBox WorldBounds = FBox(ForceInit);
	FCustomNavBuildSettings Settings;
};
