// Created for CustomNavigationUnreal

#pragma once

#include "CoreMinimal.h"

struct FCustomNavCancellation;
struct FCustomNavSolidVolume;

/** Tests whether a solid's half-spaces intersect its declared footprint and height interval. */
class FCustomNavSolidPlaneIntersection
{
public:
	[[nodiscard]] static bool IsFeasible(
		const FCustomNavSolidVolume& Volume, double Winding, const FCustomNavCancellation* Cancellation);

private:
	// Distance in cm allowed for roundoff on the boundaries of the solid.
	static constexpr double PlaneTolerance = 1.e-4;

	[[nodiscard]] static bool FindFeasiblePointOnPlane(const FPlane& Boundary, TConstArrayView<FPlane> PriorPlanes,
		double Radius, const FCustomNavCancellation* Cancellation, FVector& OutPoint);
	static void ClipPolygon(const FPlane& Plane, TConstArrayView<FVector> Input, TArray<FVector>& Output);
	[[nodiscard]] static bool IsCancelled(const FCustomNavCancellation* Cancellation);
};
