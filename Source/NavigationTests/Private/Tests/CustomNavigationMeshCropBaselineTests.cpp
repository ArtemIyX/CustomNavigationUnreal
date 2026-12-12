// Created by Stalker7274

#include "Tests/CustomNavigationMeshCropTestEnv.h"
#include "Tests/CustomNavigationTestMeshes.h"
#include "Data/Struct/CustomNavigationStaticMeshGeometry.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A mesh of a million triangles collected for 8 x 8 tiles: every tile gets its part, and the log says how long it took
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavMeshCropBaselineTest, "CustomNavigation.StaticMeshes.CropBaseline", FCustomNavMeshCropTestEnv::Flags)

bool FCustomNavMeshCropBaselineTest::RunTest(const FString& Parameters)
{
	constexpr int32 QuadsPerAxis = 708;
	constexpr int32 TilesPerAxis = 8;
	constexpr int32 NumTiles = TilesPerAxis * TilesPerAxis;
	constexpr double HalfSize = 4800.0;
	FCustomNavMeshCropTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	Env.GetProvider().SetGeometry(FCustomNavTestMeshes::MakeTerrain(QuadsPerAxis, HalfSize));
	// The first collection also extracts the mesh, which is not what this test measures.
	const int32 NumIndices = Env.Collect(FBox(ForceInit)).Indices.Num();
	int64 WholeIndices = 0;
	const double WholeMs = Env.MeasureCollect(FBox(ForceInit), WholeIndices);
	TestEqual(TEXT("The whole mesh is sent again"), WholeIndices, static_cast<int64>(NumIndices));

	int64 TileIndices = 0;
	const double FirstMs =
		Env.MeasureCollect(FCustomNavTestMeshes::MakeTileBounds(0, TilesPerAxis, HalfSize), TileIndices);
	double OthersMs = 0.0;
	for (int32 Tile = 1; Tile < NumTiles; ++Tile)
	{
		OthersMs += Env.MeasureCollect(FCustomNavTestMeshes::MakeTileBounds(Tile, TilesPerAxis, HalfSize), TileIndices);
	}
	TestTrue(TEXT("The tiles cover the mesh"), TileIndices >= WholeIndices);
	TestTrue(TEXT("The tiles do not get the whole mesh"), TileIndices < 2 * WholeIndices);
	AddInfo(FString::Printf(
		TEXT("%d triangles: whole mesh %.2f ms, first tile %.2f ms, each of the other %d tiles %.2f ms"),
		NumIndices / FCustomNavTestMeshes::TrianglePoints, WholeMs, FirstMs, NumTiles - 1, OthersMs / (NumTiles - 1)));
	return true;
}

#endif
