// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationAreaCost.h"
#include "Data/Struct/CustomNavigationPolygonRef.h"

/** One polygon found by a reachability search. */
struct FCustomNavReachablePolygon
{
	FCustomNavPolygonRef Polygon;
	/** World-space point where the search entered the polygon [cm]: the start for the start polygon, else a portal midpoint. */
	FVector Location = FVector::ZeroVector;
	/** Cheapest traversal cost from the start to Location; never above the request's MaxCost. */
	FCustomNavAreaCost::FCost Cost = 0.f;
	/** Area id of the polygon. */
	uint8 Area = 0;
};
