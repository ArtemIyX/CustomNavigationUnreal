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
	 * mirroring transform. Vertices are the part's own, each once; Indices index them.
	 */
	static void OrientOutward(TConstArrayView<FVector> Vertices, TArrayView<int32> Indices);

	/**
	 * Solid volume of the part: the convex hull of its vertices seen from above as footprint and the planes of its
	 * outward triangles, so only the body itself is carved and the floor under a rounded bottom stays. Obstacle-only
	 * parts get a solid top. Vertices are the part's own, each once; Indices must face outward (see OrientOutward).
	 * Returns false when the part is flat.
	 */
	[[nodiscard]] static bool MakeSolidVolume(TConstArrayView<FVector> Vertices, TConstArrayView<int32> Indices,
		bool bIsObstacleOnly, FCustomNavSolidVolume& OutVolume);

private:
	static constexpr int32 MinHullPoints = 3;

	[[nodiscard]] static FVector ComputeCentroid(TConstArrayView<FVector> Vertices);
	static void AppendPlanes(
		TConstArrayView<FVector> Vertices, TConstArrayView<int32> Indices, TArray<FPlane>& OutPlanes);
};
