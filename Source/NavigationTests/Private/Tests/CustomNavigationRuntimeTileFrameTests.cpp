// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTileScene.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A region moved to another frame ends work held for the old one, and old keys reach nothing in the new grid
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeTileFrameReplacementTest,
	"CustomNavigation.Runtime.TileFrameReplacement", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileFrameReplacementTest::RunTest(const FString& Parameters)
{
	const FVector OldCenter(0.0, 0.0, 0.0);
	// Off by one tile, so both grids cover the shared corner under different coordinates.
	const FVector NewCenter(FCustomNavTileTestEnv::TileSize, FCustomNavTileTestEnv::TileSize, 0.0);
	const FCustomNavRegionKey Key(TEXT("TileFrameReplacement"));
	const FCustomNavTileLoadRequest OldLoad =
		FCustomNavRuntimeTileScene::MakeLoad(FCustomNavRuntimeTileScene::MakeKey(Key, FIntPoint(0, 0)),
			FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(OldCenter));
	FCustomNavRegionBuildRequest NewRegion = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, NewCenter);
	++NewRegion.CoordinateFrame;
	FCustomNavTileLoadRequest NewLoad = OldLoad;
	NewLoad.Key.CoordinateFrame = NewRegion.CoordinateFrame;
	NewLoad.Key.Coord = FIntPoint(1, 1);
	NewLoad.Geometry = FCustomNavRuntimeTestScene::MakeFloor(NewCenter);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, OldCenter)))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Env.GetGate().HoldBake(Key, OldLoad.Key.Coord);
	const FCustomNavSubmitResult Held = Runtime.SubmitTileLoad(OldLoad);
	const FCustomNavRequestHandle HeldHandle = Env.TestAccepted(TEXT("Held load"), Held);
	TestTrue(TEXT("The old load is held"), Env.GetGate().WaitForHeldBake());

	TestTrue(TEXT("The new frame starts unloaded"), Env.SetUpStreaming(NewRegion));
	Env.GetGate().ReleaseBakes();
	Env.TestTile(TEXT("Held load"), Env.WaitForTile(TEXT("Held load"), HeldHandle), ECustomNavBuildStatus::Superseded);
	Env.TestRefused(
		TEXT("Load with the old key"), Runtime.SubmitTileLoad(OldLoad), ECustomNavSubmitStatus::UnknownRegion);
	Env.TestRefused(TEXT("Update with the old key"),
		Runtime.SubmitTileUpdate(FCustomNavRuntimeTileScene::MakeUpdate(OldLoad, Held.Generation)),
		ECustomNavSubmitStatus::UnknownRegion);
	Env.TestRefused(TEXT("Unload with the old key"),
		Runtime.SubmitTileUnload(FCustomNavRuntimeTileScene::MakeUnload(OldLoad.Key, Held.Generation)),
		ECustomNavSubmitStatus::UnknownRegion);

	FCustomNavTileResolveRequest Resolve;
	Resolve.Region = Key;
	Resolve.Point = NewCenter;
	TestEqual(TEXT("Point in the old frame"), Runtime.ResolveTile(Resolve).Status,
		ECustomNavTileResolveStatus::UnknownRegion);
	Resolve.CoordinateFrame = NewRegion.CoordinateFrame;
	TestTrue(TEXT("The same point in the new frame"), Runtime.ResolveTile(Resolve).Key == NewLoad.Key);

	// The next publication would carry the old tile if it had reached the new grid.
	TestTrue(TEXT("A tile loads in the new frame"), Env.LoadTile(NewLoad) != 0);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("Only the new tile is published"),
		Mesh.IsValid() && Mesh->Tiles.Num() == 1 && Mesh->FindTile(NewLoad.Key.Coord) != nullptr);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A load held for a replaced grid ends as superseded and leaves no tile in the new one, even in the same frame number
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeTileFrameReuseTest, "CustomNavigation.Runtime.TileFrameReuse", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileFrameReuseTest::RunTest(const FString& Parameters)
{
	const FVector OldCenter(0.0, 0.0, 0.0);
	const FVector NewCenter(FCustomNavTileTestEnv::TileSize, FCustomNavTileTestEnv::TileSize, 0.0);
	const FCustomNavRegionKey Key(TEXT("TileFrameReuse"));
	const FCustomNavTileLoadRequest OldLoad =
		FCustomNavRuntimeTileScene::MakeLoad(FCustomNavRuntimeTileScene::MakeKey(Key, FIntPoint(0, 0)),
			FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(OldCenter));
	FCustomNavTileLoadRequest NewLoad = OldLoad;
	NewLoad.Key.Coord = FIntPoint(1, 1);
	NewLoad.Geometry = FCustomNavRuntimeTestScene::MakeFloor(NewCenter);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, OldCenter)))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Env.GetGate().HoldBake(Key, OldLoad.Key.Coord);
	const FCustomNavRequestHandle Held = Env.TestAccepted(TEXT("Held load"), Runtime.SubmitTileLoad(OldLoad));
	TestTrue(TEXT("The old load is held"), Env.GetGate().WaitForHeldBake());
	TestTrue(TEXT("The new grid starts unloaded"),
		Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, NewCenter)));
	Env.GetGate().ReleaseBakes();
	Env.TestTile(TEXT("Held load"), Env.WaitForTile(TEXT("Held load"), Held), ECustomNavBuildStatus::Superseded);

	TestTrue(TEXT("A tile loads in the new grid"), Env.LoadTile(NewLoad) != 0);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("Only the new tile is published"),
		Mesh.IsValid() && Mesh->Tiles.Num() == 1 && Mesh->FindTile(NewLoad.Key.Coord) != nullptr);
	return true;
}

#endif
