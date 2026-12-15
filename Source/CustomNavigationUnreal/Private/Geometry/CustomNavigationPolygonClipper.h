// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

struct FCustomNavCancellation;

/**
 * Sutherland-Hodgman clipping of convex polygons against axis-aligned planes, in double precision. The caller owns the
 * output and scratch arrays, so a loop that clips many polygons reuses their memory instead of allocating per call.
 */
class FCustomNavPolygonClipper
{
public:
	/**
	 * Keeps the part of a convex polygon inside Box. Fewer than 3 points remain when it misses the box. Polygon,
	 * OutPolygon and Scratch must be three different arrays.
	 */
	static void ClipToBox(
		const TArray<FVector>& Polygon, const FBox& Box, TArray<FVector>& OutPolygon, TArray<FVector>& Scratch);

	/** Clips against X and Y; an interrupted clip leaves OutPolygon empty. */
	static void ClipToBoxXY(const TArray<FVector>& Polygon, const FBox& Box, TArray<FVector>& OutPolygon,
		TArray<FVector>& Scratch, const FCustomNavCancellation* Cancellation = nullptr);

private:
	/** One clipping step: keeps Point[Axis] <= Limit, or >= Limit with bKeepAbove. */
	[[nodiscard]] static bool ClipToAxis(const TArray<FVector>& In, int32 Axis, double Limit, bool bKeepAbove,
		TArray<FVector>& Out, const FCustomNavCancellation* Cancellation);

	static void ClipToAxes(const TArray<FVector>& Polygon, const FBox& Box, int32 NumAxes, TArray<FVector>& OutPolygon,
		TArray<FVector>& Scratch, const FCustomNavCancellation* Cancellation);
};
