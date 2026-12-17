// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationAreaCost.h"
#include "Data/Struct/CustomNavigationAreaFilter.h"
#include "Data/Struct/CustomNavigationQueryStart.h"
#include "Data/Struct/CustomNavigationReachabilityLimits.h"
#include "Data/Struct/CustomNavigationRegionKey.h"

/**
 * Input of FCustomNavRuntime::SubmitReachability: every polygon an agent at the start can reach for at most MaxCost.
 * The cost of a polygon is the cheapest sum, along the polygons crossed, of the distance travelled in each polygon
 * times its area cost. Distances run between the points where the search enters the polygons (portal midpoints), as in
 * Detour's own Dijkstra searches, so they approximate the travel distance rather than follow a straightened route.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavReachabilityRequest
{
	using FCost = FCustomNavAreaCost::FCost;

	/** Most entries AreaCosts may hold: one per area id. */
	static constexpr int32 MaxAreaCosts = CustomNavigation::Area::Max + 1;

	/** Region and agent profile whose current navmesh is searched. */
	FCustomNavRegionKey Key;
	FCustomNavQueryStart Start;
	FCustomNavAreaFilter Filter;
	/** Cost multipliers per area; an area listed twice keeps its last entry. At most MaxAreaCosts entries. */
	TArray<FCustomNavAreaCost> AreaCosts;
	/** Budget: polygons that cost more are not returned. Finite and not negative. */
	FCost MaxCost = 0.f;
	FCustomNavReachabilityLimits Limits;

	[[nodiscard]] bool IsValid() const;
};
