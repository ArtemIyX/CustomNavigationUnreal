// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationAreaFilter.h"
#include "Data/Struct/CustomNavigationPathRequest.h"
#include "Data/Struct/CustomNavigationRegionKey.h"

/** Input of FCustomNavRuntime::SubmitProjection: find the navmesh point nearest to Point inside a box around it. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavProjectionRequest
{
	/** Region and agent profile whose current navmesh is searched. */
	FCustomNavRegionKey Key;
	/** World-space point [cm]. */
	FVector Point = FVector::ZeroVector;
	/**
	 * Half size of the search box around Point [cm]; every component in (0, FCustomNavPathRequest::MaxProjectionExtent].
	 * Only a point inside the box is returned, so a polygon that merely overlaps it with no part of its surface inside
	 * does not count.
	 */
	FVector Extent = FCustomNavPathRequest::DefaultProjectionExtent;
	FCustomNavAreaFilter Filter;

	[[nodiscard]] bool IsValid() const;
};
