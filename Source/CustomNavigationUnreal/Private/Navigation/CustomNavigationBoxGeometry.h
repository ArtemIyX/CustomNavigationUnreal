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
	 * Solid volume of the box. Only possible when one box axis is vertical (any yaw, and pitch or roll in 90 degree steps),
	 * because the volume is a vertical prism. Returns false for tilted boxes.
	 */
	[[nodiscard]] static bool MakeSolidVolume(
		const FTransform& BoxToWorld, const FVector& Extent, FCustomNavSolidVolume& OutVolume);

	/** World-space axis-aligned bounds of the box. */
	[[nodiscard]] static FBox ComputeBounds(const FTransform& BoxToWorld, const FVector& Extent);

private:
	static constexpr int32 NumAxes = 3;
	static constexpr int32 NumCorners = 8;
	/** |axis.Z| of a unit box axis above which the axis counts as vertical. */
	static constexpr double VerticalAxisThreshold = 1.0 - 1e-4;

	static FVector GetCornerSign(int32 Corner);
	static int32 FindVerticalAxis(const FTransform& BoxToWorld);
};
