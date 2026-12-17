// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationQueryStatus.h"
#include "Data/Enums/CustomNavigationReachabilityTruncation.h"
#include "Data/Struct/CustomNavigationPolygonRef.h"
#include "Data/Struct/CustomNavigationReachablePolygon.h"

/** Output of a reachability search, collected with FCustomNavRuntime::CollectReachability. */
struct FCustomNavReachabilityResult
{
	ECustomNavQueryStatus Status = ECustomNavQueryStatus::None;
	/** Revision of the navmesh the query ran on; 0 when no navmesh was used. */
	uint64 Revision = 0;
	/** Whether a limit cut the search short. Polygons are complete only when this is None. Success only. */
	ECustomNavReachabilityTruncation Truncation = ECustomNavReachabilityTruncation::None;
	/** Polygon the search started on. Success only. */
	FCustomNavPolygonRef StartPolygon;
	/**
	 * Reachable polygons in order of increasing cost, the start polygon first. Every cost is final, also when the search
	 * was truncated. Empty for every status but Success.
	 */
	TArray<FCustomNavReachablePolygon> Polygons;
};
