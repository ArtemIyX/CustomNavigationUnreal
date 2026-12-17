// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationQueryStatus.h"
#include "Data/Struct/CustomNavigationPolygonRef.h"

/** Output of a projection, collected with FCustomNavRuntime::CollectProjections. */
struct FCustomNavProjectionResult
{
	ECustomNavQueryStatus Status = ECustomNavQueryStatus::None;
	/** Revision of the navmesh the query ran on; 0 when no navmesh was used. */
	uint64 Revision = 0;
	/** World-space point on the navmesh surface inside the search box [cm]. Set only on Success. */
	FVector Location = FVector::ZeroVector;
	/** Polygon that holds Location. Set only on Success. */
	FCustomNavPolygonRef Polygon;
	/** Area id of Polygon. Set only on Success. */
	uint8 Area = 0;
};
