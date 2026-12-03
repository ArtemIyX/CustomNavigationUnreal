// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

struct FCustomNavSolidVolume;

/** Geometry of a box given by a transform and an unscaled half extent (UBoxComponent style). */
class FCustomNavBoxGeometry
{
public:
	/** 8 corners and 12 triangles with outward winding; a mirroring scale (negative determinant) is rewound. */
	static void MakeTriangles(
		const FTransform& BoxToWorld, const FVector& Extent, TArray<FVector>& OutVertices, TArray<int32>& OutIndices);

	/**
	 * Solid volume of the box. Only possible when one box axis is vertical within numerical precision (any yaw, and
	 * pitch or roll in 90 degree steps), because the volume is a prism with a flat top. Returns false for tilted boxes,
	 * even slightly tilted ones: on a long, shallow ramp a flat top would cut into the walkable top on the low side.
	 */
	[[nodiscard]] static bool MakeSolidVolume(
		const FTransform& BoxToWorld, const FVector& Extent, FCustomNavSolidVolume& OutVolume);

	/**
	 * Vertical prism around any box: the convex hull of its corners seen from above, from its lowest to its highest
	 * corner. Covers tilted boxes too, but also the space under a raised side, so it is meant for obstacle-only boxes.
	 * Returns false only for a box that is flat when seen from above.
	 */
	[[nodiscard]] static bool MakeHullVolume(
		const FTransform& BoxToWorld, const FVector& Extent, FCustomNavSolidVolume& OutVolume);

	/** World-space axis-aligned bounds of the box. */
	[[nodiscard]] static FBox ComputeBounds(const FTransform& BoxToWorld, const FVector& Extent);

private:
	static constexpr int32 NumAxes = 3;
	static constexpr int32 NumCorners = 8;
	/**
	 * Largest horizontal length of a unit box axis that still counts as vertical: the sine of the tilt. Covers rounding
	 * of 90 degree rotations only; 1e-6 drops 0.005 cm over 50 m, far below one height cell.
	 */
	static constexpr double MaxVerticalAxisTiltSine = 1e-6;

	static FVector GetCornerSign(int32 Corner);
	static int32 FindVerticalAxis(const FTransform& BoxToWorld);
	/** Convex hull (Andrew's monotone chain), counter-clockwise, without collinear points. Sorts Points. */
	static void ComputeConvexHull(TArray<FVector2D>& Points, TArray<FVector2D>& OutHull);
	static double Cross(const FVector2D& Origin, const FVector2D& A, const FVector2D& B);
	static bool IsLexicallyLess(const FVector2D& A, const FVector2D& B);
};
