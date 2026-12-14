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

#endif
