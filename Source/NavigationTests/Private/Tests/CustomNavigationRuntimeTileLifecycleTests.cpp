// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTileScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Requests that do not fit the tile's lifecycle have defined answers and leave every published mesh alone
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeTileInvalidLifecycleTest,
	"CustomNavigation.Runtime.TileInvalidLifecycle", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileInvalidLifecycleTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FVector FullCenter(6000.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("TileInvalidLifecycle"));
	const FCustomNavRegionKey FullKey(TEXT("FullRegion"));
	const FCustomNavRuntimeTileScene::FGeometry Floor = FCustomNavRuntimeTestScene::MakeFloor(Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center)))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavRegionBuildRequest Streaming = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center);
	const FCustomNavTileKey Loaded = FCustomNavRuntimeTileScene::MakeKey(Runtime, Streaming, FIntPoint(0, 0));
	const FCustomNavTileKey Unloaded = FCustomNavRuntimeTileScene::MakeKey(Runtime, Streaming, FIntPoint(1, 1));
	const FCustomNavTileLoadRequest Load =
		FCustomNavRuntimeTileScene::MakeLoad(Loaded, FCustomNavRuntimeTileScene::FirstInput, Floor);
	const uint64 Generation = Env.LoadTile(Load);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	const FCustomNavRegionMeshPtr FullMesh =
		Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(FullKey, FullCenter));
	if (!TestTrue(TEXT("Both regions are published"), Generation != 0 && Mesh.IsValid() && FullMesh.IsValid()))
	{
		return false;
	}

	FCustomNavTileLoadRequest UnloadedInput = Load;
	UnloadedInput.Key = Unloaded;
	Env.TestRefused(TEXT("Update of an unloaded tile"),
		Runtime.SubmitTileUpdate(FCustomNavRuntimeTileScene::MakeUpdate(UnloadedInput, Generation)),
		ECustomNavSubmitStatus::UnknownTile);
	const FCustomNavTileCompletion NoOp = Env.UnloadTile(FCustomNavRuntimeTileScene::MakeUnload(Unloaded, Generation));
	Env.TestTile(TEXT("Unload of an unloaded tile"), NoOp, ECustomNavBuildStatus::Success);
	TestEqual(TEXT("Unload of an unloaded tile: on the published revision"), NoOp.Revision, Mesh->Revision);

	FCustomNavTileLoadRequest OtherInput = Load;
	++OtherInput.InputRevision;
	Env.TestRefused(TEXT("Update of another generation"),
		Runtime.SubmitTileUpdate(FCustomNavRuntimeTileScene::MakeUpdate(OtherInput, Generation + 1)),
		ECustomNavSubmitStatus::StaleRevision);
	Env.TestRefused(TEXT("Unload of another generation"),
		Runtime.SubmitTileUnload(FCustomNavRuntimeTileScene::MakeUnload(Loaded, Generation + 1)),
		ECustomNavSubmitStatus::StaleRevision);
	Env.TestRefused(TEXT("Load of a loaded tile with other input"), Runtime.SubmitTileLoad(OtherInput),
		ECustomNavSubmitStatus::InvalidInput);

	for (const FIntPoint& Outside : {FIntPoint(FCustomNavTileTestEnv::TilesPerAxis, 0), FIntPoint(0, -1)})
	{
		FCustomNavTileLoadRequest OutsideLoad = Load;
		OutsideLoad.Key.Coord = Outside;
		const FCustomNavSubmitResult Result = Runtime.SubmitTileLoad(OutsideLoad);
		Env.TestRefused(TEXT("Load outside the grid"), Result, ECustomNavSubmitStatus::InvalidInput);
		TestTrue(TEXT("Load outside the grid: says why"),
			Result.Diagnostics.Contains(ECustomNavDiagnosticCode::InvalidTileRequest));
		Env.TestRefused(TEXT("Unload outside the grid"),
			Runtime.SubmitTileUnload(FCustomNavRuntimeTileScene::MakeUnload(OutsideLoad.Key, Generation)),
			ECustomNavSubmitStatus::InvalidInput);
	}

	FCustomNavTileLoadRequest OtherFrame = Load;
	++OtherFrame.Key.CoordinateFrame;
	Env.TestRefused(
		TEXT("Load in another frame"), Runtime.SubmitTileLoad(OtherFrame), ECustomNavSubmitStatus::UnknownRegion);
	FCustomNavTileLoadRequest OtherRegion = Load;
	OtherRegion.Key.Region = FCustomNavRegionKey(TEXT("Unknown"));
	Env.TestRefused(
		TEXT("Load of an unknown region"), Runtime.SubmitTileLoad(OtherRegion), ECustomNavSubmitStatus::UnknownRegion);
	FCustomNavTileLoadRequest NoRegion = Load;
	NoRegion.Key.Region = FCustomNavRegionKey();
	Env.TestRefused(
		TEXT("Load without a region"), Runtime.SubmitTileLoad(NoRegion), ECustomNavSubmitStatus::InvalidInput);
	FCustomNavTileLoadRequest NullChunk = UnloadedInput;
	NullChunk.Geometry.Add(nullptr);
	Env.TestRefused(
		TEXT("Load with a null chunk"), Runtime.SubmitTileLoad(NullChunk), ECustomNavSubmitStatus::InvalidInput);

	FCustomNavTileLoadRequest FullTile = Load;
	FullTile.Key = FCustomNavRuntimeTileScene::MakeKey(
		Runtime, FCustomNavRuntimeTestScene::MakeFloorRegion(FullKey, FullCenter), Loaded.Coord);
	const FCustomNavSubmitResult FullResult = Runtime.SubmitTileLoad(FullTile);
	Env.TestRefused(TEXT("Tile load of a full region"), FullResult, ECustomNavSubmitStatus::InvalidInput);
	TestTrue(TEXT("Tile load of a full region: says why"),
		FullResult.Diagnostics.Contains(ECustomNavDiagnosticCode::InvalidTileRequest));
	const FCustomNavSubmitResult Update = Runtime.SubmitUpdate(
		FCustomNavRuntimeTestScene::MakeUpdate(Key, Floor, FCustomNavTileTestEnv::GetTileBounds(Center, Loaded.Coord)));
	Env.TestRefused(TEXT("Region update of a streaming region"), Update, ECustomNavSubmitStatus::InvalidInput);
	TestTrue(TEXT("Region update of a streaming region: says why"),
		Update.Diagnostics.Contains(ECustomNavDiagnosticCode::InvalidTileRequest));
	FCustomNavRegionBuildRequest StreamingWithGeometry = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center);
	StreamingWithGeometry.Geometry = Floor;
	Env.TestRefused(TEXT("Streaming region with geometry"), Runtime.SubmitRegion(StreamingWithGeometry),
		ECustomNavSubmitStatus::InvalidInput);

	TestTrue(TEXT("The streaming mesh is untouched"), Runtime.GetCurrentMesh(Key) == Mesh);
	TestTrue(TEXT("The full mesh is untouched"), Runtime.GetCurrentMesh(FullKey) == FullMesh);
	TestEqual(TEXT("Nothing else was baked"), Env.GetGate().GetBakes().Num(), 1 + FCustomNavTileTestEnv::NumTiles);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A cancelled change is withdrawn, a later change supersedes an unfinished one, and region changes end tile requests
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeTileWithdrawTest, "CustomNavigation.Runtime.TileWithdraw", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileWithdrawTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("TileWithdraw"));
	const FCustomNavRegionBuildRequest Streaming = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center);
	const FCustomNavRuntimeTileScene::FGeometry Floor = FCustomNavRuntimeTestScene::MakeFloor(Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(Streaming))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileLoadRequest First =
		FCustomNavRuntimeTileScene::MakeLoad(FCustomNavRuntimeTileScene::MakeKey(Runtime, Streaming, FIntPoint(0, 0)),
			FCustomNavRuntimeTileScene::FirstInput, Floor);
	FCustomNavTileLoadRequest Second = First;
	Second.Key.Coord = FIntPoint(1, 0);
	if (Env.LoadTile(First) == 0)
	{
		return false;
	}

	Env.GetGate().HoldBake(Key, Second.Key.Coord);
	const FCustomNavRequestHandle Cancelled = Env.TestAccepted(TEXT("Cancelled load"), Runtime.SubmitTileLoad(Second));
	TestTrue(TEXT("The cancelled load is held"), Env.GetGate().WaitForHeldBake());
	TestTrue(TEXT("The load can be cancelled"), Runtime.Cancel(Cancelled));
	Env.TestTile(
		TEXT("Cancelled load"), Env.WaitForTile(TEXT("Cancelled load"), Cancelled), ECustomNavBuildStatus::Cancelled);
	// A duplicate of the loaded tile waits for the publication without the withdrawn tile.
	const FCustomNavTileCompletion Republished =
		Env.WaitForTile(TEXT("Republication"), Env.TestAccepted(TEXT("Republication"), Runtime.SubmitTileLoad(First)));
	Env.TestTile(TEXT("Republication"), Republished, ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Withdrawn = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("Only the first tile is published"), Withdrawn.IsValid() && Withdrawn->Tiles.Num() == 1);

	const FCustomNavSubmitResult Load = Runtime.SubmitTileLoad(Second);
	const FCustomNavRequestHandle Superseded = Env.TestAccepted(TEXT("Superseded load"), Load);
	TestTrue(TEXT("The superseded load is held"), Env.GetGate().WaitForHeldBake());
	FCustomNavTileLoadRequest NewInput = Second;
	++NewInput.InputRevision;
	const FCustomNavRequestHandle Update = Env.TestAccepted(
		TEXT("Update"), Runtime.SubmitTileUpdate(FCustomNavRuntimeTileScene::MakeUpdate(NewInput, Load.Generation)));
	Env.TestTile(TEXT("Superseded load"), Env.WaitForTile(TEXT("Superseded load"), Superseded),
		ECustomNavBuildStatus::Superseded);
	Env.GetGate().ReleaseBakes();
	const FCustomNavTileCompletion Updated = Env.WaitForTile(TEXT("Update"), Update);
	Env.TestTile(TEXT("Update"), Updated, ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Both = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("Both tiles are published"), Both.IsValid() && Both->Tiles.Num() == 2);
	TestTrue(TEXT("The update names the publication"), Both.IsValid() && Updated.Revision == Both->Revision);

	FCustomNavTileLoadRequest Third = First;
	Third.Key.Coord = FIntPoint(1, 1);
	Env.GetGate().HoldBake(Key, Third.Key.Coord);
	const FCustomNavRequestHandle Replaced = Env.TestAccepted(TEXT("Replaced load"), Runtime.SubmitTileLoad(Third));
	TestTrue(TEXT("The replaced load is held"), Env.GetGate().WaitForHeldBake());
	TestTrue(TEXT("The region is replaced"), Env.SetUpStreaming(Streaming));
	Env.TestTile(
		TEXT("Replaced load"), Env.WaitForTile(TEXT("Replaced load"), Replaced), ECustomNavBuildStatus::Superseded);
	Third.Key = FCustomNavRuntimeTileScene::MakeKey(Runtime, Streaming, Third.Key.Coord);
	const FCustomNavRequestHandle Removed = Env.TestAccepted(TEXT("Removed load"), Runtime.SubmitTileLoad(Third));
	TestTrue(TEXT("The removed load is held"), Env.GetGate().WaitForHeldBake());
	TestTrue(TEXT("The region is removed"), Runtime.RemoveRegion(Key));
	Env.TestTile(
		TEXT("Removed load"), Env.WaitForTile(TEXT("Removed load"), Removed), ECustomNavBuildStatus::Cancelled);
	Env.GetGate().ReleaseBakes();
	TestTrue(TEXT("The tiles of the removed region are freed"), Env.WaitForGeometryRelease(TEXT("Removed region")));
	Env.TestNothingHeld(TEXT("After the region was removed"));
	return true;
}

#endif
