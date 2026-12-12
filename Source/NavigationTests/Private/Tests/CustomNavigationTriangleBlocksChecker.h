// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/Internal/CustomNavigationTriangleBlocks.h"

#if WITH_DEV_AUTOMATION_TESTS

class FAutomationTestBase;
struct FCustomNavStaticMeshGeometry;
struct FRandomStream;

/** Builds the triangle blocks of one mesh and checks them against its triangles. The mesh must outlive it. */
class FCustomNavTriangleBlocksChecker
{
public:
	FCustomNavTriangleBlocksChecker(
		FAutomationTestBase& InTest, const FString& InName, const FCustomNavStaticMeshGeometry& InGeometry);

	/** Every triangle is in exactly one block, and the blocks follow the mesh order. */
	void TestLayout() const;
	/** No triangle that touches one of many random boxes is in a block that does not. */
	void TestRandomBounds(FRandomStream& Random) const;
	/** A block with a non-finite corner touches every box, since nothing is known about where its triangle is. */
	void TestNonFiniteBlocks() const;
	/** Part of the blocks that touch Bounds. */
	[[nodiscard]] double ComputeTouchedShare(const FBox& Bounds) const;

private:
	[[nodiscard]] int32 CountHiddenTriangles(const FBox& Bounds) const;
	[[nodiscard]] bool HasNonFiniteCorner(int32 Block) const;
	[[nodiscard]] FBox ComputeFiniteBounds() const;

	FAutomationTestBase& Test;
	FString Name;
	const FCustomNavStaticMeshGeometry& Geometry;
	FCustomNavTriangleBlocks Blocks;
};

#endif
