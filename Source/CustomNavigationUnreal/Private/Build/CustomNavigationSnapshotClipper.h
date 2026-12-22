// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

struct FCustomNavBuildSettings;
struct FCustomNavBuildSnapshot;
struct FCustomNavCancellation;
struct FCustomNavSolidVolume;
struct FCustomNavSnapshotVolume;

/**
 * Brings provider geometry into a snapshot clipped to the region plus a few cells, in double precision. Recast turns
 * triangle and prism bounds into grid indices with unchecked float->int casts, so huge geometry must never reach it
 * as it is. One clipper serves a whole snapshot and keeps its polygon buffers, since a large mesh can send many
 * triangles across the edge of the region.
 */
class FCustomNavSnapshotClipper
{
public:
	/** InClipBounds: geometry kept, see ComputeClipBounds. InOrigin: origin of Recast local space. */
	FCustomNavSnapshotClipper(const FBox& InClipBounds, const FVector& InOrigin);

	/** The region plus the slack the build keeps; geometry entirely outside it never reaches the navmesh. */
	[[nodiscard]] static FBox ComputeClipBounds(const FBox& RegionBounds, const FCustomNavBuildSettings& Settings);
	[[nodiscard]] static double GetHorizontalClipMargin(const FCustomNavBuildSettings& Settings);

	/** Converts a solid to Recast space. Returns false if nothing is near the region or conversion was cancelled. */
	[[nodiscard]] bool ToSnapshotVolume(const FCustomNavSolidVolume& Volume, FCustomNavSnapshotVolume& Out,
		const FCustomNavCancellation* Cancellation) const;

	/** Appends a vertex in Recast space, clamped to the clip bounds (only triangles inside them use it unchanged). */
	void AppendVertex(const FVector& World, FCustomNavBuildSnapshot& Out) const;

	[[nodiscard]] bool IsInside(const FVector& World) const;

	/**
	 * Appends the part of the triangle (A, B, C) inside the clip bounds as a fan with its own vertices, with the same
	 * winding as the fast path. Returns the number of triangles appended.
	 */
	int32 AppendClippedTriangle(
		const FVector& A, const FVector& B, const FVector& C, uint8 Area, FCustomNavBuildSnapshot& Out);

	/** Appends one triangle of existing vertex indices; the axis swap mirrors the space, so B and C trade places. */
	static void AppendTriangleIndices(int32 A, int32 B, int32 C, uint8 Area, FCustomNavBuildSnapshot& Out);

private:
	/** Converts the non-vertical planes of a convex solid to heights over the Recast x/z plane. */
	[[nodiscard]] static bool ConvertPlanes(TConstArrayView<FPlane> Planes, const FVector& Origin,
		FCustomNavSnapshotVolume& Out, const FCustomNavCancellation* Cancellation);
	[[nodiscard]] static bool IsCancelled(const FCustomNavCancellation* Cancellation);

	FBox ClipBounds;
	FVector Origin;
	/** Buffers of AppendClippedTriangle, kept between calls so that clipping does not allocate per triangle. */
	TArray<FVector> TrianglePoints;
	TArray<FVector> ClippedPolygon;
	TArray<FVector> ClipScratch;
};
