// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeBurst.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTileScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A region switches between full and streaming, and a new submission drops its loaded tiles with their geometry
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeTileModeSwitchTest, "CustomNavigation.Runtime.TileModeSwitch", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileModeSwitchTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("TileModeSwitch"));
	const FCustomNavRegionBuildRequest Streaming = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center);
	const FCustomNavRegionBuildRequest Full = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	FCustomNavTileLoadRequest First = FCustomNavRuntimeTileScene::MakeLoad(
		FCustomNavTileKey(), FCustomNavRuntimeTileScene::FirstInput, Full.Geometry);
	FCustomNavTileLoadRequest Second = First;
	Second.Key.Coord = FIntPoint(1, 0);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(Streaming))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	First.Key = FCustomNavRuntimeTileScene::MakeKey(Runtime, Streaming, FIntPoint(0, 0));
	Second.Key = FCustomNavRuntimeTileScene::MakeKey(Runtime, Streaming, FIntPoint(1, 0));
	TestTrue(TEXT("The first tile is loaded"), Env.LoadTile(First) != 0);
	TestTrue(TEXT("The second tile is loaded"), Env.LoadTile(Second) != 0);
	TestTrue(TEXT("Loaded tiles hold their geometry"), Runtime.GetStats().GeometryBytes > 0);
	TestTrue(TEXT("A new submission drops the tiles"), Env.SetUpStreaming(Streaming));
	// No tile changes before this wait, so no later builder turn could free what the old builder state still holds.
	TestTrue(TEXT("Their geometry is freed"), Env.WaitForGeometryRelease(TEXT("Dropped tiles")));
	Second.Key = FCustomNavRuntimeTileScene::MakeKey(Runtime, Streaming, Second.Key.Coord);

	Env.GetGate().HoldBake(Key, Second.Key.Coord);
	const FCustomNavRequestHandle Waiting = Env.TestAccepted(TEXT("Waiting load"), Runtime.SubmitTileLoad(Second));
	TestTrue(TEXT("The waiting load is held"), Env.GetGate().WaitForHeldBake());
	const FCustomNavRequestHandle Build = Env.TestAccepted(TEXT("Full build"), Runtime.SubmitRegion(Full));
	Env.TestTile(
		TEXT("Waiting load"), Env.WaitForTile(TEXT("Waiting load"), Waiting), ECustomNavBuildStatus::Superseded);
	Env.GetGate().ReleaseBakes();
	Env.TestBuild(
		TEXT("Full build"), Env.WaitForBuild(TEXT("Full build"), Build), ECustomNavBuildStatus::Success, true);
	Env.TestMatchesFreshBuild(TEXT("Full after streaming"), Full);
	Env.TestRefused(
		TEXT("Stale load after mode switch"), Runtime.SubmitTileLoad(First), ECustomNavSubmitStatus::UnknownRegion);
	First.Key = FCustomNavRuntimeTileScene::MakeKey(Runtime, Full, First.Key.Coord);
	Env.TestRefused(
		TEXT("Tile load of the full region"), Runtime.SubmitTileLoad(First), ECustomNavSubmitStatus::InvalidInput);

	TestTrue(TEXT("Streaming after full drops the mesh"), Env.SetUpStreaming(Streaming));
	First.Key = FCustomNavRuntimeTileScene::MakeKey(Runtime, Streaming, First.Key.Coord);
	TestTrue(TEXT("A tile loads after the switch"), Env.LoadTile(First) != 0);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("Only the loaded tile is published"), Mesh.IsValid() && Mesh->Tiles.Num() == 1);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A tile that fails to bake fails its requests; a duplicate bakes it again, and an update with good input publishes it
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeTileFailedBuildTest, "CustomNavigation.Runtime.TileFailedBuild", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileFailedBuildTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("TileFailedBuild"));
	const FCustomNavRuntimeTileScene::FGeometry Floor = FCustomNavRuntimeTestScene::MakeFloor(Center);
	FCustomNavRuntimeTileScene::FGeometry BrokenInput = Floor;
	BrokenInput.Add(FCustomNavRuntimeTestScene::MakeBrokenBox(FCustomNavRuntimeTestScene::MakeRouteObstacle(Center)));
	FCustomNavTileLoadRequest Broken =
		FCustomNavRuntimeTileScene::MakeLoad(FCustomNavTileKey(), FCustomNavRuntimeTileScene::FirstInput, BrokenInput);
	FCustomNavTileLoadRequest Repaired = Broken;
	++Repaired.InputRevision;
	Repaired.Geometry = Floor;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center)))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Broken.Key = FCustomNavRuntimeTileScene::MakeKey(
		Runtime, FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center), FIntPoint(0, 0));
	Repaired.Key = Broken.Key;
	const FCustomNavSubmitResult Load = Runtime.SubmitTileLoad(Broken);
	const FCustomNavTileCompletion Failure =
		Env.WaitForTile(TEXT("Broken load"), Env.TestAccepted(TEXT("Broken load"), Load));
	Env.TestTile(TEXT("Broken load"), Failure, ECustomNavBuildStatus::InvalidInput);
	TestTrue(TEXT("Broken load: names the failed tile"),
		Failure.Diagnostics.Contains(ECustomNavDiagnosticCode::TileBuildFailed));
	TestFalse(TEXT("Nothing is published"), Runtime.GetCurrentMesh(Key).IsValid());

	const FCustomNavTileCompletion Retry = Env.WaitForTile(
		TEXT("Duplicate after the failure"), Env.TestAccepted(TEXT("Duplicate"), Runtime.SubmitTileLoad(Broken)));
	Env.TestTile(TEXT("Duplicate after the failure"), Retry, ECustomNavBuildStatus::InvalidInput);
	TestEqual(TEXT("The duplicate baked the failed tile again"), Env.GetGate().GetBakes().Num(), 2);

	const FCustomNavTileCompletion Fixed = Env.WaitForTile(TEXT("Update with good input"),
		Env.TestAccepted(TEXT("Update"),
			Runtime.SubmitTileUpdate(FCustomNavRuntimeTileScene::MakeUpdate(Repaired, Load.Generation))));
	Env.TestTile(TEXT("Update with good input"), Fixed, ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("The repaired tile is published"), Mesh.IsValid() && Fixed.Revision == Mesh->Revision);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Tile requests share the build and geometry limits, and each collector leaves the other kind's results alone
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeTileLimitsTest, "CustomNavigation.Runtime.TileLimits", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileLimitsTest::RunTest(const FString& Parameters)
{
	constexpr int32 MaxBuildRequests = 2;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("TileLimits"));
	const FCustomNavRegionBuildRequest Streaming = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center);
	FCustomNavTileLoadRequest First = FCustomNavRuntimeTileScene::MakeLoad(
		FCustomNavTileKey(), FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(Center));
	FCustomNavTileLoadRequest Second = First;
	Second.Key.Coord = FIntPoint(1, 0);
	FCustomNavTileLoadRequest Third = First;
	Third.Key.Coord = FIntPoint(0, 1);
	FCustomNavRuntimeConfig Config;
	Config.MaxBuildRequests = MaxBuildRequests;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config) || !Env.SetUpStreaming(Streaming))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	First.Key = FCustomNavRuntimeTileScene::MakeKey(Runtime, Streaming, FIntPoint(0, 0));
	Second.Key = FCustomNavRuntimeTileScene::MakeKey(Runtime, Streaming, FIntPoint(1, 0));
	Third.Key = FCustomNavRuntimeTileScene::MakeKey(Runtime, Streaming, FIntPoint(0, 1));
	Env.GetGate().HoldBake(Key, First.Key.Coord);
	const TArray<FCustomNavRequestHandle> Handles = {
		Env.TestAccepted(TEXT("First load"), Runtime.SubmitTileLoad(First)),
		Env.TestAccepted(TEXT("Second load"), Runtime.SubmitTileLoad(Second))};
	TestTrue(TEXT("The first load is held"), Env.GetGate().WaitForHeldBake());
	const int64 HeldBytes = Runtime.GetStats().GeometryBytes;
	Env.TestRefused(
		TEXT("Load over the request limit"), Runtime.SubmitTileLoad(Third), ECustomNavSubmitStatus::QueueFull);
	Env.TestRefused(TEXT("No-op unload over the request limit"),
		Runtime.SubmitTileUnload(FCustomNavRuntimeTileScene::MakeUnload(Third.Key, 0)),
		ECustomNavSubmitStatus::QueueFull);
	TestEqual(TEXT("Refused loads hold no geometry"), Runtime.GetStats().GeometryBytes, HeldBytes);

	TArray<FCustomNavRequestHandle> AsBuilds = Handles;
	TArray<FCustomNavBuildCompletion> NoBuilds;
	Runtime.CollectBuilds(AsBuilds, NoBuilds);
	TestTrue(TEXT("The build collector drops tile handles"), AsBuilds.IsEmpty() && NoBuilds.IsEmpty());
	Env.GetGate().ReleaseBakes();
	const TArray<FCustomNavTileCompletion> Loads = Env.WaitForTiles(TEXT("Loads"), Handles);
	FCustomNavRuntimeBurst::TestOneResultEach(*this, TEXT("Loads"), Handles, Loads);
	for (const FCustomNavTileCompletion& Completion : Loads)
	{
		Env.TestTile(TEXT("Load"), Completion, ECustomNavBuildStatus::Success);
	}

	const FCustomNavRequestHandle Setup = Env.TestAccepted(TEXT("Setup"), Runtime.SubmitRegion(Streaming));
	TArray<FCustomNavRequestHandle> AsTiles = {Setup};
	TArray<FCustomNavTileCompletion> NoTiles;
	Runtime.CollectTiles(AsTiles, NoTiles);
	TestTrue(TEXT("The tile collector drops a build handle"), AsTiles.IsEmpty() && NoTiles.IsEmpty());
	Env.TestBuild(TEXT("Setup"), Env.WaitForBuild(TEXT("Setup"), Setup), ECustomNavBuildStatus::NoGeometry, true);
	TestTrue(TEXT("The dropped tiles free their geometry"), Env.WaitForGeometryRelease(TEXT("Dropped tiles")));
	Env.TestNothingHeld(TEXT("After the new setup"));

	FCustomNavRuntimeConfig Tiny;
	Tiny.MaxGeometryBytes = 1;
	FCustomNavRuntimeTestEnv TinyEnv(*this);
	if (!TinyEnv.Init(Tiny) || !TinyEnv.SetUpStreaming(Streaming))
	{
		return false;
	}
	First.Key = FCustomNavRuntimeTileScene::MakeKey(TinyEnv.GetRuntime(), Streaming, First.Key.Coord);
	const FCustomNavSubmitResult TooLarge = TinyEnv.GetRuntime().SubmitTileLoad(First);
	TinyEnv.TestRefused(TEXT("Load that can never fit"), TooLarge, ECustomNavSubmitStatus::InvalidInput);
	TestTrue(TEXT("Load that can never fit: says why"),
		TooLarge.Diagnostics.Contains(ECustomNavDiagnosticCode::SubmissionTooLarge));
	return true;
}

#endif
