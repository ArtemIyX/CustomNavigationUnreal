// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

struct FCustomNavSolidVolume;

/** Helpers for one closed convex part (a simple collision shape) already in world space. */
class FCustomNavConvexSolid
{
public:
	/**
	 * Turns every triangle of the part away from its centroid. Works for any winding the source data had, also after a
	 * mirroring transform. Indices index Vertices.
	 */
	static void OrientOutward(TConstArrayView<FVector> Vertices, TArrayView<int32> Indices);

	/**
	 * Solid volume of the part: the convex hull of its vertices seen from above as footprint, from its lowest point up
	 * to the lowest point of its walkable top (triangles not steeper than MaxSlopeDegrees), so the part's own walkable
	 * top is kept. Obstacle-only parts get a solid-top volume up to their highest point instead. Returns false when the
	 * part is flat seen from above or its walkable top touches its bottom (a wedge resting on its slope).
	 */
	[[nodiscard]] static bool MakeSolidVolume(TConstArrayView<FVector> Vertices, TConstArrayView<int32> Indices,
		bool bIsObstacleOnly, double MaxSlopeDegrees, FCustomNavSolidVolume& OutVolume);

private:
	static constexpr int32 MinHullPoints = 3;

	[[nodiscard]] static FVector ComputeCentroid(TConstArrayView<FVector> Vertices, TConstArrayView<int32> Indices);
	[[nodiscard]] static double FindWalkableTopZ(
		TConstArrayView<FVector> Vertices, TConstArrayView<int32> Indices, double MaxSlopeDegrees, double FallbackZ);
};
