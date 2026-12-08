// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationPathLimits.h"
#include "Navigation/CustomNavigationTypes.h"

/** Input of UCustomNavigationWorldSubsystem::FindPath. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavPathRequest
{
	/** Half size of the box searched around an endpoint for the navmesh [cm]: tight horizontally, tall vertically. */
	static const FVector DefaultProjectionExtent;
	/**
	 * Upper bound of every ProjectionExtent component [cm]. Detour visits every tile cell the projection box touches,
	 * and the cells of a single-tile navmesh are as wide as the region, so a huge extent would stall the game thread.
	 */
	static constexpr double MaxProjectionExtent = 100000.0;

	/** Region and agent profile whose current navmesh is searched. */
	FCustomNavRegionKey Key;
	/** World-space start [cm]. Projected onto the navmesh within ProjectionExtent. */
	FVector Start = FVector::ZeroVector;
	/** World-space goal [cm]. Projected onto the navmesh within ProjectionExtent. */
	FVector Goal = FVector::ZeroVector;
	/** Half size of the box searched around Start and Goal [cm]; every component in (0, MaxProjectionExtent]. */
	FVector ProjectionExtent = DefaultProjectionExtent;
	FCustomNavPathLimits Limits;

	/** False for a request FindPath rejects with InvalidInput. */
	[[nodiscard]] bool IsValid() const;
};
