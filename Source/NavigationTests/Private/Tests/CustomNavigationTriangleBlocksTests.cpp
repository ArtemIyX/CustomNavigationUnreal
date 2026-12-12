// Created by Stalker7274

#include "Tests/CustomNavigationMeshCropTestEnv.h"
#include "Tests/CustomNavigationTestMeshes.h"
#include "Tests/CustomNavigationTriangleBlocksChecker.h"
#include "Data/Struct/CustomNavigationStaticMeshGeometry.h"
#include "Math/RandomStream.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Triangle blocks never hide a triangle that touches a box, and leave out most of an ordered mesh
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTriangleBlocksTest, "CustomNavigation.StaticMeshes.TriangleBlocks", FCustomNavMeshCropTestEnv::Flags)

bool FCustomNavTriangleBlocksTest::RunTest(const FString& Parameters)
{
	constexpr int32 QuadsPerAxis = 256;
	constexpr int32 TilesPerAxis = 8;
	constexpr double HalfSize = 4800.0;
	/** Not a multiple of the block size, so the last block is a short one. */
	constexpr int32 SoupTriangles = 5000;
	/** Not even one block. */
	constexpr int32 FewTriangles = 5;
	constexpr double MaxTouchedShare = 0.1;
	FRandomStream Random(FCustomNavMeshCropTestEnv::RandomSeed);

	const FCustomNavStaticMeshGeometry Terrain = FCustomNavTestMeshes::MakeTerrain(QuadsPerAxis, HalfSize);
	const FCustomNavTriangleBlocksChecker TerrainChecker(*this, TEXT("Terrain"), Terrain);
	TerrainChecker.TestLayout();
	TerrainChecker.TestRandomBounds(Random);
	for (int32 Tile = 0; Tile < TilesPerAxis * TilesPerAxis; ++Tile)
	{
		const FBox TileBounds = FCustomNavTestMeshes::MakeTileBounds(Tile, TilesPerAxis, HalfSize);
		const double TouchedShare = TerrainChecker.ComputeTouchedShare(TileBounds);
		TestTrue(FString::Printf(TEXT("Tile %d needs %.3f of the blocks"), Tile, TouchedShare),
			TouchedShare > 0.0 && TouchedShare <= MaxTouchedShare);
	}

	const FCustomNavStaticMeshGeometry Soup = FCustomNavTestMeshes::MakeSoup(Random, SoupTriangles, HalfSize, false);
	const FCustomNavTriangleBlocksChecker SoupChecker(*this, TEXT("Soup"), Soup);
	SoupChecker.TestLayout();
	SoupChecker.TestRandomBounds(Random);

	const FCustomNavStaticMeshGeometry BrokenSoup =
		FCustomNavTestMeshes::MakeSoup(Random, SoupTriangles, HalfSize, true);
	const FCustomNavTriangleBlocksChecker BrokenSoupChecker(*this, TEXT("Soup with non-finite corners"), BrokenSoup);
	BrokenSoupChecker.TestRandomBounds(Random);
	BrokenSoupChecker.TestNonFiniteBlocks();

	const FCustomNavStaticMeshGeometry Few = FCustomNavTestMeshes::MakeSoup(Random, FewTriangles, HalfSize, false);
	const FCustomNavTriangleBlocksChecker FewChecker(*this, TEXT("A few triangles"), Few);
	FewChecker.TestLayout();
	FewChecker.TestRandomBounds(Random);

	const FCustomNavStaticMeshGeometry Empty;
	const FCustomNavTriangleBlocksChecker EmptyChecker(*this, TEXT("No triangles"), Empty);
	EmptyChecker.TestLayout();
	return true;
}

#endif
