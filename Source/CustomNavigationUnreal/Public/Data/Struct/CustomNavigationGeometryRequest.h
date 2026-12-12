// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationBuildSettings.h"
#include "Data/Struct/CustomNavigationRegionKey.h"

/** What the coordinator asks providers for. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavGeometryRequest
{
	/** World-space volume of the build [cm]. Return every source that intersects it; chunks may extend beyond it. */
	FBox WorldBounds = FBox(ForceInit);
	/**
	 * WorldBounds plus the slack the build keeps [cm]. Triangles and solids entirely outside it are dropped by the
	 * build, so a provider may leave them out of its chunks. Invalid when unknown: send whole sources.
	 */
	FBox KeepBounds = FBox(ForceInit);
	FName AgentProfile;
	/** MaxSlopeDegrees of the region's settings: surfaces steeper than this are not walkable anyway. */
	float MaxSlopeDegrees = FCustomNavBuildSettings().MaxSlopeDegrees;
};
