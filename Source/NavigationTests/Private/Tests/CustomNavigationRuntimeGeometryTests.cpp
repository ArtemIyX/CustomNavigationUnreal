// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Large chunks: one that stays is still found by every tile, and one that replaces another is found at its own place
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeReplacedChunkTest, "CustomNavigation.Runtime.ReplacedChunk", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeReplacedChunkTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("ReplacedChunk"));
	FBox OldBox =
		FCustomNavRuntimeTestScene::MakeObstacleBounds(FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 1)));
	FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	Region.Geometry.Add(
		FCustomNavRuntimeTestScene::MakeLargeBox(FCustomNavRuntimeTestScene::MakeRouteObstacle(Center)));
	Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeLargeBox(OldBox));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.BuildRegion(Region).IsValid())
	{
		return false;
	}
	for (const FIntPoint& Coord : {FIntPoint(0, 0), FIntPoint(1, 0), FIntPoint(0, 1)})
	{
		const FString What = FString::Printf(TEXT("Moved to %s"), *Coord.ToString());
		const FBox NewBox =
			FCustomNavRuntimeTestScene::MakeObstacleBounds(FCustomNavTileTestEnv::GetTileCenter(Center, Coord));
		// Frees the old chunk first, so the new one may get its address.
		Region.Geometry.Pop();
		Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeLargeBox(NewBox));
		FCustomNavRegionUpdateRequest Update = FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, OldBox);
		Update.DirtyBounds.Add(NewBox);
		const FCustomNavRequestHandle Handle = Env.TestAccepted(What, Env.GetRuntime().SubmitUpdate(Update));
		Env.TestBuild(What, Env.WaitForBuild(What, Handle), ECustomNavBuildStatus::Success, true);
		Env.TestMatchesFreshBuild(What, Region);
		OldBox = NewBox;
	}
	Env.TestNothingHeld(TEXT("After the last update"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeClippedUpdateTest, "CustomNavigation.Runtime.ClippedUpdate", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeClippedUpdateTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("ClippedUpdate"));
	FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, FVector::ZeroVector);
	const double HalfCellHeight = Region.Region.Settings.CellHeight / 2.0;
	Region.Region.WorldBounds.Max.Z = HalfCellHeight;

	FBox Obstacle = FCustomNavRuntimeTestScene::MakeRouteObstacle(FVector::ZeroVector);
	Obstacle.Min.Z = Region.Region.WorldBounds.Max.Z + HalfCellHeight / 2.0;
	Obstacle.Max.Z = Obstacle.Min.Z + Region.Region.Settings.CellHeight;
	const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk =
		MakeShared<FCustomNavGeometryChunk, ESPMode::ThreadSafe>();
	Chunk->Key = FCustomNavSourceKey(TEXT("ClippedObstacle"), 0);
	FCustomNavSolidVolume& Solid = Chunk->SolidVolumes.AddDefaulted_GetRef();
	Solid.MinZ = Obstacle.Min.Z;
	Solid.MaxZ = Obstacle.Max.Z;
	Solid.bSolidTop = true;
	Solid.Footprint = {FVector2D(Obstacle.Min.X, Obstacle.Min.Y), FVector2D(Obstacle.Max.X, Obstacle.Min.Y),
		FVector2D(Obstacle.Max.X, Obstacle.Max.Y), FVector2D(Obstacle.Min.X, Obstacle.Max.Y)};

	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FCustomNavRegionMeshPtr Baseline = Env.BuildRegion(Region);
	if (!Baseline.IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Region.Geometry.Add(Chunk);
	const FCustomNavRegionUpdateRequest AddSolid =
		FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, Obstacle);
	const FCustomNavRequestHandle Addition = Env.TestAccepted(TEXT("Add solid"), Runtime.SubmitUpdate(AddSolid));
	const FCustomNavBuildCompletion Added = Env.WaitForBuild(TEXT("Added solid"), Addition);
	Env.TestBuild(TEXT("Added solid"), Added, ECustomNavBuildStatus::Success, true);
	const FCustomNavRegionMeshPtr MeshWithSolid = Runtime.GetCurrentMesh(Key);
	if (!TestTrue(TEXT("The solid invalidates the region"), MeshWithSolid.IsValid() && MeshWithSolid != Baseline))
	{
		return false;
	}
	TestTrue(TEXT("The solid affects the baked floor"),
		MeshWithSolid->PolyVertices != Baseline->PolyVertices || MeshWithSolid->PolyIndices != Baseline->PolyIndices);
	Env.TestMatchesFreshBuild(TEXT("Added solid above the raster"), Region);

	Region.Geometry.Pop();
	const FCustomNavRequestHandle Removal = Env.TestAccepted(TEXT("Remove solid"),
		Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, Obstacle)));
	const FCustomNavBuildCompletion Removed = Env.WaitForBuild(TEXT("Removed solid"), Removal);
	Env.TestBuild(TEXT("Removed solid"), Removed, ECustomNavBuildStatus::Success, true);
	Env.TestMatchesFreshBuild(TEXT("Removed solid above the raster"), Region);
	return true;
}

#endif
