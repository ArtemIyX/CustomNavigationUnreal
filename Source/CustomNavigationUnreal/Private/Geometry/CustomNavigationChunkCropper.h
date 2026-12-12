// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

class FCustomNavVertexRemap;
struct FCustomNavCropSource;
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
	 * Whole triangles, indices in range and Areas empty or one per triangle. Anything else cannot be cropped; the
	 * collector and the build report it as it is.
	 */
	[[nodiscard]] static bool IsWellFormed(const FCustomNavStaticMeshGeometry& Geometry, TConstArrayView<uint8> Areas);

	/**
	 * Replaces Out with the triangles (with their areas) and volumes touching KeepBounds, in their original order.
	 * VertexRemap is scratch memory, best shared by many crops.
	 */
	static void Crop(const FCustomNavCropSource& Source, const FBox& KeepBounds, FCustomNavVertexRemap& VertexRemap,
		FCustomNavCroppedChunk& Out);

private:
	static void CropTriangles(const FCustomNavCropSource& Source, const FBox& KeepBounds,
		FCustomNavVertexRemap& VertexRemap, FCustomNavCroppedChunk& Out);
	[[nodiscard]] static FBox ComputeTriangleBounds(const FCustomNavStaticMeshGeometry& Geometry, int32 Triangle);
	static void KeepTriangle(const FCustomNavCropSource& Source, int32 Triangle, FCustomNavVertexRemap& VertexRemap,
		FCustomNavCroppedChunk& Out);
	[[nodiscard]] static FBox ComputeVolumeBounds(const FCustomNavSolidVolume& Volume);
};
