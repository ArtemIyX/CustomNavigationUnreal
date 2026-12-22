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
	FCustomNavRegionBuildRequest NewRegion = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, NewCenter);
	++NewRegion.CoordinateFrame;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, OldCenter)))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileLoadRequest OldLoad = FCustomNavRuntimeTileScene::MakeLoad(
		FCustomNavRuntimeTileScene::MakeKey(
			Runtime, FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, OldCenter), FIntPoint(0, 0)),
		FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(OldCenter));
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
	const FCustomNavTileLoadRequest NewLoad =
		FCustomNavRuntimeTileScene::MakeLoad(FCustomNavRuntimeTileScene::MakeKey(Runtime, NewRegion, FIntPoint(1, 1)),
			FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(NewCenter));
	TestTrue(TEXT("The same point in the new frame"), Runtime.ResolveTile(Resolve).Key == NewLoad.Key);

	// The next publication would carry the old tile if it had reached the new grid.
	TestTrue(TEXT("A tile loads in the new frame"), Env.LoadTile(NewLoad) != 0);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("Only the new tile is published"),
		Mesh.IsValid() && Mesh->Tiles.Num() == 1 && Mesh->FindTile(NewLoad.Key.Coord) != nullptr);
	TestTrue(TEXT("Original frame is reused"),
		Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, OldCenter)));
	Env.TestRefused(TEXT("A key from the original frame does not revive"), Runtime.SubmitTileLoad(OldLoad),
		ECustomNavSubmitStatus::UnknownRegion);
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
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, OldCenter)))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileLoadRequest OldLoad = FCustomNavRuntimeTileScene::MakeLoad(
		FCustomNavRuntimeTileScene::MakeKey(
			Runtime, FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, OldCenter), FIntPoint(0, 0)),
		FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(OldCenter));
	Env.GetGate().HoldBake(Key, OldLoad.Key.Coord);
	const FCustomNavSubmitResult Accepted = Runtime.SubmitTileLoad(OldLoad);
	const FCustomNavRequestHandle Held = Env.TestAccepted(TEXT("Held load"), Accepted);
	TestTrue(TEXT("The old load is held"), Env.GetGate().WaitForHeldBake());
	TestTrue(TEXT("The new grid starts unloaded"),
		Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, NewCenter)));
	Env.GetGate().ReleaseBakes();
	Env.TestTile(TEXT("Held load"), Env.WaitForTile(TEXT("Held load"), Held), ECustomNavBuildStatus::Superseded);

	Env.TestRefused(TEXT("Old resolved load after same-frame replacement"), Runtime.SubmitTileLoad(OldLoad),
		ECustomNavSubmitStatus::UnknownRegion);
	Env.TestRefused(TEXT("Old resolved update"),
		Runtime.SubmitTileUpdate(FCustomNavRuntimeTileScene::MakeUpdate(OldLoad, Accepted.Generation)),
		ECustomNavSubmitStatus::UnknownRegion);
	Env.TestRefused(TEXT("Old resolved unload"),
		Runtime.SubmitTileUnload(FCustomNavRuntimeTileScene::MakeUnload(OldLoad.Key, Accepted.Generation)),
		ECustomNavSubmitStatus::UnknownRegion);
	const FCustomNavRegionBuildRequest Replacement = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, NewCenter);
	const FCustomNavTileKey SameCoord = FCustomNavRuntimeTileScene::MakeKey(Runtime, Replacement, OldLoad.Key.Coord);
	TestTrue(TEXT("Identical coordinates under reused frame have distinct keys"), SameCoord != OldLoad.Key);
	TSet<FCustomNavTileKey> Keys = {SameCoord, OldLoad.Key};
	TestEqual(TEXT("Both grid identities survive hashing"), Keys.Num(), 2);
	const FCustomNavTileLoadRequest NewLoad =
		FCustomNavRuntimeTileScene::MakeLoad(FCustomNavRuntimeTileScene::MakeKey(Runtime, Replacement, FIntPoint(1, 1)),
			FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(NewCenter));
	TestTrue(TEXT("A tile loads in the new grid"), Env.LoadTile(NewLoad) != 0);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("Only the new tile is published"),
		Mesh.IsValid() && Mesh->Tiles.Num() == 1 && Mesh->FindTile(NewLoad.Key.Coord) != nullptr);
	TestTrue(TEXT("Remove region"), Runtime.RemoveRegion(Key));
	TestTrue(TEXT("Recreate original grid and frame"),
		Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, OldCenter)));
	Env.TestRefused(TEXT("Original key cannot revive after removal"), Runtime.SubmitTileLoad(OldLoad),
		ECustomNavSubmitStatus::UnknownRegion);
	Env.TestRefused(TEXT("Replacement key cannot revive after removal"), Runtime.SubmitTileLoad(NewLoad),
		ECustomNavSubmitStatus::UnknownRegion);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeTilePublicationReplacementTest,
	"CustomNavigation.Runtime.TilePublicationReplacement", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTilePublicationReplacementTest::RunTest(const FString& Parameters)
{
	const FVector OldCenter = FVector::ZeroVector;
	const FVector NewCenter(FCustomNavTileTestEnv::TileSize, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("TilePublicationReplacement"));
	const FCustomNavRegionBuildRequest OldRegion = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, OldCenter);
	const FCustomNavRegionBuildRequest NewRegion = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, NewCenter);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(OldRegion))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileLoadRequest OldLoad =
		FCustomNavRuntimeTileScene::MakeLoad(FCustomNavRuntimeTileScene::MakeKey(Runtime, OldRegion, FIntPoint(0, 0)),
			FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(OldCenter));
	Env.GetGate().HoldPublication();
	const FCustomNavRequestHandle OldHandle = Env.TestAccepted(TEXT("Old load"), Runtime.SubmitTileLoad(OldLoad));
	if (!TestTrue(TEXT("Old mesh is assembled"), Env.GetGate().WaitForHeldPublication()))
	{
		return false;
	}
	if (!Env.SetUpStreaming(NewRegion))
	{
		return false;
	}
	Env.TestTile(TEXT("Old load"), Env.WaitForTile(TEXT("Old load"), OldHandle), ECustomNavBuildStatus::Superseded);
	const FCustomNavTileLoadRequest NewLoad =
		FCustomNavRuntimeTileScene::MakeLoad(FCustomNavRuntimeTileScene::MakeKey(Runtime, NewRegion, FIntPoint(1, 0)),
			FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(NewCenter));
	Env.GetGate().HoldBake(Key, NewLoad.Key.Coord);
	const FCustomNavRequestHandle NewHandle = Env.TestAccepted(TEXT("New load"), Runtime.SubmitTileLoad(NewLoad));
	Env.GetGate().ReleasePublication();
	if (!TestTrue(TEXT("Builder reached replacement bake"), Env.GetGate().WaitForHeldBake()))
	{
		return false;
	}
	TestFalse(TEXT("Old completed mesh cannot publish"), Runtime.GetCurrentMesh(Key).IsValid());
	Env.GetGate().ReleaseBakes();
	Env.TestTile(TEXT("New load"), Env.WaitForTile(TEXT("New load"), NewHandle), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("Only replacement tile published"),
		Mesh.IsValid() && Mesh->Tiles.Num() == 1 && Mesh->FindTile(NewLoad.Key.Coord) != nullptr);
	return true;
}

#endif
