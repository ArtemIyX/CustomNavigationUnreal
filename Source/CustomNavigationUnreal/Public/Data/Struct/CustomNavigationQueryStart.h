// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationPathRequest.h"
#include "Data/Struct/CustomNavigationPolygonRef.h"

/**
 * Where a raycast or a reachability search starts: on a polygon from an earlier query result, or on the polygon nearest
 * to Location within ProjectionExtent.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavQueryStart
{
	/** World-space start [cm]. With Polygon set it is moved to the closest point of that polygon. */
	FVector Location = FVector::ZeroVector;
	/** Half size of the box searched around Location when Polygon is not set [cm]; see FCustomNavPathRequest. */
	FVector ProjectionExtent = FCustomNavPathRequest::DefaultProjectionExtent;
	/**
	 * Optional start polygon. It must belong to the revision the query runs on and pass the area filter, otherwise the
	 * query ends with InvalidStart.
	 */
	FCustomNavPolygonRef Polygon;

	[[nodiscard]] bool IsValid() const;
};
