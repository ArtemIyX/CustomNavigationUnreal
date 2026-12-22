// Created by Stalker7274

#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Tests/CustomNavigationRuntimeTileScene.h"
#include "Tests/CustomNavigationTileGeometryTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
// ---------------------------------------------------------------------------------------------------------------------
// The diagonal neighbour is an input like the others: it is waited for, and its geometry is baked in
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileGeometryCornerTest, "CustomNavigation.TileGeometry.Corner", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavTileGeometryCornerTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("Corner"));
	const FVector Origin = FCustomNavTileGeometryTestScene::GetOrigin();
	const uint64 Undeclared = FCustomNavTileGeometryTestScene::Undeclared;
	const FIntPoint GridSize(2, 2);
	FCustomNavRegionBuildRequest Region = FCustomNavTileGeometryTestScene::MakeRegion(Key);
	Region.Region.WorldBounds = FCustomNavResidencyTestScene::MakeRegion(Key, Origin, GridSize).Region.WorldBounds;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(Region))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey Tile = FCustomNavRuntimeTileScene::MakeKey(Runtime, Region, FIntPoint(0, 0));
	const FCustomNavTileKey Right = FCustomNavRuntimeTileScene::MakeKey(Runtime, Region, FIntPoint(1, 0));
	const FCustomNavTileKey Above = FCustomNavRuntimeTileScene::MakeKey(Runtime, Region, FIntPoint(0, 1));
	const FCustomNavTileKey Diagonal = FCustomNavRuntimeTileScene::MakeKey(Runtime, Region, FIntPoint(1, 1));
	for (const FCustomNavTileKey& Declared : {Tile, Right, Above})
	{
		FCustomNavTileGeometryTestScene::Apply(Env, Declared.ToString(),
			FCustomNavTileGeometryTestScene::MakeFloor(Declared, Undeclared), ECustomNavBuildStatus::Success);
	}
	const FCustomNavSubmitResult Load = Runtime.SubmitTileLoad(FCustomNavTileGeometryTestScene::MakeLoad(Tile));
	Env.TestTile(TEXT("Load without the diagonal"),
		Env.WaitForTile(TEXT("Load without the diagonal"), Env.TestAccepted(TEXT("Load without the diagonal"), Load)),
		ECustomNavBuildStatus::MissingInput);
	FCustomNavTileGeometryTestScene::TestMissing(*this, Runtime, Tile, {Diagonal.Coord});

	const uint64 Floor = FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Declare the diagonal"),
		FCustomNavTileGeometryTestScene::MakeFloor(Diagonal, Undeclared), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Full = Runtime.GetCurrentMesh(Key);
	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Empty the diagonal"),
		FCustomNavTileGeometryTestScene::MakeEmpty(Diagonal, Floor), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Notched = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("The floor of the diagonal shapes the corner of the tile"),
		Full.IsValid() && Notched.IsValid() && Full->PolyVertices != Notched->PolyVertices);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Only the chunks of a declaration that reach a tile are baked into it
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavTileGeometryChunkCullingTest, "CustomNavigation.TileGeometry.ChunkCulling",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavTileGeometryChunkCullingTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("ChunkCulling"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey Middle =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::Middle);
	const FCustomNavRegionMeshPtr Clean = Runtime.GetCurrentMesh(Key);
	FCustomNavTileGeometryRequest Broken = FCustomNavTileGeometryTestScene::MakeFloor(
		Middle, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, Middle));
	Broken.Geometry.Add(FCustomNavRuntimeTestScene::MakeBrokenBox(FCustomNavRuntimeTestScene::MakeObstacleBounds(
		FCustomNavResidencyTestScene::GetTileCenter(FCustomNavTileGeometryTestScene::GetOrigin(), Middle.Coord))));
	FCustomNavTileGeometryTestScene::Apply(
		Env, TEXT("Declare a broken chunk out of reach"), Broken, ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Rebuilt = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("The tile was baked again"), Rebuilt.IsValid() && Rebuilt != Clean);
	FCustomNavResidencyTestScene::TestSameMesh(*this, TEXT("Beside the broken chunk"), Rebuilt, Clean);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A declaration that waits for a bake ends exactly once with its region or its runtime, and gives its input back
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileGeometryEndingTest, "CustomNavigation.TileGeometry.Ending", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavTileGeometryEndingTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("Ending"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	FCustomNavTileKey West = FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FCustomNavRequestHandle Resubmitted = FCustomNavTileGeometryTestScene::HoldChange(Env, West);
	TestTrue(
		TEXT("The region is submitted again"), Env.SetUpStreaming(FCustomNavTileGeometryTestScene::MakeRegion(Key)));
	Env.TestTile(
		TEXT("Resubmission"), Env.WaitForTile(TEXT("Resubmission"), Resubmitted), ECustomNavBuildStatus::Superseded);
	FCustomNavTileState StaleState;
	TestFalse(TEXT("Old key has no state after resubmission"), Runtime.GetTileState(West, StaleState));
	Env.TestRefused(TEXT("Old key cannot declare into the replacement grid"),
		Runtime.SubmitTileGeometry(
			FCustomNavTileGeometryTestScene::MakeFloor(West, FCustomNavTileGeometryTestScene::Undeclared)),
		ECustomNavSubmitStatus::UnknownRegion);
	West = FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, West.Coord);
	FCustomNavTileGeometryTestScene::TestState(
		*this, Runtime, West, ECustomNavTileQueryState::Unloaded, ECustomNavTileGeometryState::Missing);
	TestTrue(TEXT("The old declarations are freed"), Env.WaitForGeometryRelease(TEXT("Old declarations")));
	Env.GetGate().ReleaseBakes();

	TestTrue(TEXT("The row is set up for the removal"), FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key));
	West = FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, West.Coord);
	const FCustomNavRequestHandle Removed = FCustomNavTileGeometryTestScene::HoldChange(Env, West);
	TestTrue(TEXT("The region is removed"), Runtime.RemoveRegion(Key));
	Env.TestTile(TEXT("Removal"), Env.WaitForTile(TEXT("Removal"), Removed), ECustomNavBuildStatus::Cancelled);
	TestTrue(TEXT("The removed declarations are freed"), Env.WaitForGeometryRelease(TEXT("Removed declarations")));
	Env.GetGate().ReleaseBakes();

	TestTrue(TEXT("The row is set up for the shutdown"), FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key));
	West = FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, West.Coord);
	const FCustomNavRequestHandle Stopped = FCustomNavTileGeometryTestScene::HoldChange(Env, West);
	Runtime.Shutdown();
	Env.TestTile(TEXT("Shutdown"), Env.WaitForTile(TEXT("Shutdown"), Stopped), ECustomNavBuildStatus::Cancelled);
	TArray<FCustomNavRequestHandle> Again = {Stopped};
	TArray<FCustomNavTileCompletion> Twice;
	Runtime.CollectTiles(Again, Twice);
	TestTrue(TEXT("The result is delivered once"), Twice.IsEmpty() && Again.IsEmpty());
	Env.TestRefused(TEXT("Declaration after the shutdown"),
		Runtime.SubmitTileGeometry(
			FCustomNavTileGeometryTestScene::MakeFloor(West, FCustomNavTileGeometryTestScene::Undeclared)),
		ECustomNavSubmitStatus::ShutDown);
	Env.TestNothingHeld(TEXT("After the shutdown"));
	return true;
}

#endif
