// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

struct FCustomNavGeometryChunk;
struct FCustomNavStaticMeshGeometry;
struct FRandomStream;

/** Generated meshes for the crop tests, and the plain crop their results are compared with. */
class FCustomNavTestMeshes
{
public:
	static constexpr int32 TrianglePoints = 3;

	/** A wavy square floor around the origin with 2 * QuadsPerAxis^2 triangles that share their vertices. */
	[[nodiscard]] static FCustomNavStaticMeshGeometry MakeTerrain(int32 QuadsPerAxis, double HalfSize);
	/**
	 * Unconnected triangles in a HalfSize cube around the origin: mostly small ones in any orientation, some that span
	 * much of the cube and, with bWithNonFinite, a few with a non-finite corner.
	 */
	[[nodiscard]] static FCustomNavStaticMeshGeometry MakeSoup(
		FRandomStream& Random, int32 NumTriangles, double HalfSize, bool bWithNonFinite);
	/** Box of a tile with its border, for a HalfSize square around the origin split into TilesPerAxis^2 tiles. */
	[[nodiscard]] static FBox MakeTileBounds(int32 Tile, int32 TilesPerAxis, double HalfSize);
	/** A box with random centre and size that overlaps MeshBounds or lies close to it, but never contains it. */
	[[nodiscard]] static FBox MakeRandomBounds(FRandomStream& Random, const FBox& MeshBounds);

	/** Tests every triangle of Full: the output the provider must produce for KeepBounds, in the same order. */
	[[nodiscard]] static FCustomNavGeometryChunk CropByFullScan(
		const FCustomNavGeometryChunk& Full, const FBox& KeepBounds);
	[[nodiscard]] static FBox ComputeTriangleBounds(
		TConstArrayView<FVector> Vertices, TConstArrayView<int32> Indices, int32 Triangle);
	/** True when both chunks hold the same bytes, non-finite corners included. */
	[[nodiscard]] static bool IsSamePayload(const FCustomNavGeometryChunk& A, const FCustomNavGeometryChunk& B);

private:
	/** A point of the box with half size HalfSize around the origin. */
	[[nodiscard]] static FVector MakeRandomPoint(FRandomStream& Random, const FVector& HalfSize);
};

#endif
