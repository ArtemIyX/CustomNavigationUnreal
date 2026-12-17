// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationAreaFilter.h"
#include "Data/Struct/CustomNavigationQueryStart.h"
#include "Data/Struct/CustomNavigationRegionKey.h"

/**
 * Input of FCustomNavRuntime::SubmitRaycast: trace along the navmesh surface from the start toward End and report
 * whether the way is clear or where it meets a walkability boundary. Like Detour's raycast the trace is 2D: it follows
 * the surface the start is on and ignores the height of End, so it suits short checks, not routes between floors.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavRaycastRequest
{
	static constexpr int32 DefaultMaxVisitedPolygons = 256;
	/** Upper bound of MaxVisitedPolygons, so a typo cannot allocate gigabytes. */
	static constexpr int32 MaxVisitedPolygonsLimit = 65535;

	/** Region and agent profile whose current navmesh is searched. */
	FCustomNavRegionKey Key;
	FCustomNavQueryStart Start;
	/** World-space target [cm]; only its X and Y are used. */
	FVector End = FVector::ZeroVector;
	FCustomNavAreaFilter Filter;
	/** Polygons the trace may cross, the start polygon included; 1..MaxVisitedPolygonsLimit. */
	int32 MaxVisitedPolygons = DefaultMaxVisitedPolygons;

	[[nodiscard]] bool IsValid() const;
};
