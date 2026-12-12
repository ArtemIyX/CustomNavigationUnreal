// Created by Stalker7274

#pragma once

/**
 * INTERNAL: exported only for automation tests. Not a stable API.
 */

#include "CoreMinimal.h"

struct FCustomNavStaticMeshGeometry;

/**
 * Bounds of consecutive runs of a mesh's triangles, so cropping the mesh to a small box skips the runs away from it
 * instead of testing every triangle. Meshes keep neighbouring triangles close together in their index buffer (the order
 * the vertex cache wants), which makes the runs compact; in a mesh with shuffled triangles nothing is skipped, and the
 * crop costs what it would without the blocks.
 *
 * Describes the geometry it was built from: build new blocks when that changes.
 */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavTriangleBlocks
{
public:
	static constexpr int32 TrianglePoints = 3;
	static constexpr int32 TrianglesPerBlock = 64;

	/** Geometry must be well formed: whole triangles whose indices are all in range. Its vertices may be non-finite. */
	explicit FCustomNavTriangleBlocks(const FCustomNavStaticMeshGeometry& Geometry);

	[[nodiscard]] int32 Num() const { return Blocks.Num(); }
	/** False only when no triangle of the block has bounds that intersect Bounds. */
	[[nodiscard]] bool MayTouch(const int32 Block, const FBox& Bounds) const { return Blocks[Block].Intersect(Bounds); }
	[[nodiscard]] int32 GetFirstTriangle(const int32 Block) const { return Block * TrianglesPerBlock; }
	/** One past the block's last triangle. */
	[[nodiscard]] int32 GetEndTriangle(const int32 Block) const
	{
		return FMath::Min(GetFirstTriangle(Block) + TrianglesPerBlock, NumTriangles);
	}

private:
	[[nodiscard]] FBox ComputeBlockBounds(const FCustomNavStaticMeshGeometry& Geometry, int32 Block) const;

	int32 NumTriangles = 0;
	TArray<FBox> Blocks;
};
