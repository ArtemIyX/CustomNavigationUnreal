// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

struct FCustomNavBuildSettings;
struct FCustomNavBuildSnapshot;
struct FCustomNavSolidVolume;
struct FCustomNavSnapshotVolume;

/**
 * Brings provider geometry into a snapshot clipped to the region plus a few cells, in double precision. Recast turns
 * triangle and prism bounds into grid indices with unchecked float->int casts, so huge geometry must never reach it
 * as it is.
 */
class FCustomNavSnapshotClipper
{
public:
	FCustomNavSnapshotClipper(const FBox& RegionBounds, const FVector& InOrigin, const FCustomNavBuildSettings& Settings);

	/** Converts a solid to Recast space. Returns false if nothing of it is near the region. */
	[[nodiscard]] bool ToSnapshotVolume(const FCustomNavSolidVolume& Volume, FCustomNavSnapshotVolume& Out) const;

	/** Appends a vertex in Recast space, clamped to the clip bounds (only triangles inside them use it unchanged). */
	void AppendVertex(const FVector& World, FCustomNavBuildSnapshot& Out) const;

	[[nodiscard]] bool IsInside(const FVector& World) const;

	/**
	 * Appends the part of the triangle (A, B, C) inside the clip bounds as a fan with its own vertices, with the same
	 * winding as the fast path. Returns the number of triangles appended.
	 */
	int32 AppendClippedTriangle(const FVector& A, const FVector& B, const FVector& C, uint8 Area, FCustomNavBuildSnapshot& Out) const;

	/** Appends one triangle of existing vertex indices; the axis swap mirrors the space, so B and C trade places. */
	static void AppendTriangleIndices(int32 A, int32 B, int32 C, uint8 Area, FCustomNavBuildSnapshot& Out);

private:
	/** Footprint grown by the obstacle padding: the Minkowski sum with a square, as a convex hull. */
	void PadFootprint(const TArray<FVector2D>& Footprint, TArray<FVector>& OutPolygon) const;

	FBox ClipBounds;
	FVector Origin;
	double ObstaclePadding = 0.0;
};
