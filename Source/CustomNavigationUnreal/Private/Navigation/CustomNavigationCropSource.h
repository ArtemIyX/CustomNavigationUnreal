// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

class FCustomNavTriangleBlocks;
struct FCustomNavStaticMeshGeometry;

/** A component's cached geometry as FCustomNavChunkCropper reads it. */
struct FCustomNavCropSource
{
	/** Must be well formed (FCustomNavChunkCropper::IsWellFormed). */
	const FCustomNavStaticMeshGeometry& Geometry;
	/** One per triangle, or empty. */
	TConstArrayView<uint8> Areas;
	/** Built from Geometry. */
	const FCustomNavTriangleBlocks& Blocks;
};
