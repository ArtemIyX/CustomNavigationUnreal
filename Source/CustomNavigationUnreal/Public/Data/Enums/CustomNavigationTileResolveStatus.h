// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationTileResolveStatus.generated.h"

/** Answer of FCustomNavRuntime::ResolveTile. Only Resolved comes with the key of a tile. */
UENUM(BlueprintType)
enum class ECustomNavTileResolveStatus : uint8
{
	/** Nothing was resolved. */
	None,
	/** The key names the one tile that owns the point. */
	Resolved,
	/** The point has a component that is not finite. */
	InvalidPoint,
	/** The region is missing, in another coordinate frame, or has a different expected grid identity. */
	UnknownRegion,
	/** The point is outside the region's grid. The outer maximum edges belong to no tile. */
	OutsideGrid
};
