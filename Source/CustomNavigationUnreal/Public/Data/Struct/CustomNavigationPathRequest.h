// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationPathLimits.h"
#include "Data/CustomNavigationTypes.h"

/** Input of a path query: UCustomNavigationWorldSubsystem::FindPath or FCustomNavRuntime::SubmitPath. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavPathRequest
{
	/** Half size of the box searched around an endpoint for the navmesh [cm]: tight horizontally, tall vertically. */
	static const FVector DefaultProjectionExtent;
	/** Upper bound of every ProjectionExtent component [cm]. */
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

	/** Validates request fields before FindPath selects a mesh and checks its local endpoint coordinates. */
	[[nodiscard]] bool IsValid() const;
};
