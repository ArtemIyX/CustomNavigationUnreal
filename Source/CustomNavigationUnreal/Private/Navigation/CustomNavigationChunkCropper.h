// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

struct FCustomNavCroppedChunk;
struct FCustomNavSolidVolume;
struct FCustomNavStaticMeshGeometry;

/**
 * Cuts a component's cached geometry down to what one region uses, so a large floor is not copied whole into every
 * small region it touches. Triangles and solid volumes are kept whole when their bounds touch the box, so the build
 * clips them exactly as it would the full geometry.
 */
class FCustomNavChunkCropper
{
public:
	/**
	 * Replaces Out with the triangles (with their areas, Areas may be empty) and volumes touching KeepBounds. Returns
	 * false and leaves Out alone for malformed geometry, which the collector and the build report as it is.
	 */
	[[nodiscard]] static bool Crop(const FCustomNavStaticMeshGeometry& Geometry, TConstArrayView<uint8> Areas,
		const FBox& KeepBounds, FCustomNavCroppedChunk& Out);

private:
	static constexpr int32 TrianglePoints = 3;

	[[nodiscard]] static bool IsWellFormed(const FCustomNavStaticMeshGeometry& Geometry, TConstArrayView<uint8> Areas);
	static void CropTriangles(const FCustomNavStaticMeshGeometry& Geometry, TConstArrayView<uint8> Areas,
		const FBox& KeepBounds, FCustomNavCroppedChunk& Out);
	/** Index of Vertex in Out, adding it on first use. */
	[[nodiscard]] static int32 RemapVertex(const FCustomNavStaticMeshGeometry& Geometry, int32 Vertex,
		TArray<int32>& VertexRemap, FCustomNavCroppedChunk& Out);
	[[nodiscard]] static FBox ComputeVolumeBounds(const FCustomNavSolidVolume& Volume);
};
