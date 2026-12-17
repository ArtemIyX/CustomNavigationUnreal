// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationReachabilityTruncation.generated.h"

/** Why a reachability search returned fewer polygons than lie within its cost budget. */
UENUM(BlueprintType)
enum class ECustomNavReachabilityTruncation : uint8
{
	/** Every polygon within the budget was returned. */
	None,
	/** The search needed more nodes than MaxSearchNodes. Polygons beyond the returned ones may still be within budget. */
	SearchLimit,
	/** More polygons are within the budget than MaxPolygons. The cheapest ones were returned. */
	OutputLimit
};
