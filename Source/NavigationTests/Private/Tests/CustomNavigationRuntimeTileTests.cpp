// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationRuntimeBurst.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTileScene.h"
#include "Algo/Reverse.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// The order in which neighbouring tiles are loaded changes neither the mesh nor the route across their seams
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeTileNeighborOrderTest, "CustomNavigation.Runtime.TileNeighborOrder",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileNeighborOrderTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("TileNeighborOrder"));
	// Every tile reads the whole floor, so a seam sees the same geometry whichever of its tiles comes first.
	const FCustomNavRegionBuildRequest Full = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center)))
	{
		return false;
	}
	TArray<FIntPoint> Coords = FCustomNavRuntimeTileScene::GetCoords();
	TArray<uint64> Generations;
	Generations.Reserve(Coords.Num());
	for (const FIntPoint& Coord : Coords)
	{
		const FCustomNavTileKey Tile = FCustomNavRuntimeTileScene::MakeKey(
			Env.GetRuntime(), FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center), Coord);
		Generations.Add(Env.LoadTile(
			FCustomNavRuntimeTileScene::MakeLoad(Tile, FCustomNavRuntimeTileScene::FirstInput, Full.Geometry)));
	}
	Env.TestMatchesFreshBuild(TEXT("Loaded in grid order"), Full);
	const FCustomNavPathResult Forward = Env.FindPath(TEXT("Loaded in grid order"), Path);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Loaded in grid order"), Forward, Path.Request);

	for (int32 Index = 0; Index < Coords.Num(); ++Index)
	{
		const FCustomNavTileKey Tile = FCustomNavRuntimeTileScene::MakeKey(
			Env.GetRuntime(), FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center), Coords[Index]);
		const FCustomNavTileCompletion Unload =
			Env.UnloadTile(FCustomNavRuntimeTileScene::MakeUnload(Tile, Generations[Index]));
		const bool bIsLast = Index == Coords.Num() - 1;
		Env.TestTile(
			Tile.ToString(), Unload, bIsLast ? ECustomNavBuildStatus::NoGeometry : ECustomNavBuildStatus::Success);
	}
	TestFalse(TEXT("Nothing is published without a loaded tile"), Env.GetRuntime().GetCurrentMesh(Key).IsValid());
	TestTrue(TEXT("The unloaded tiles free their geometry"), Env.WaitForGeometryRelease(TEXT("Unloaded tiles")));
	Env.TestNothingHeld(TEXT("After every tile was unloaded"));

	Algo::Reverse(Coords);
	for (const FIntPoint& Coord : Coords)
	{
		const FCustomNavTileKey Tile = FCustomNavRuntimeTileScene::MakeKey(
			Env.GetRuntime(), FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center), Coord);
		const uint64 Generation = Env.LoadTile(
			FCustomNavRuntimeTileScene::MakeLoad(Tile, FCustomNavRuntimeTileScene::FirstInput, Full.Geometry));
		TestFalse(TEXT("A reload gets a new generation"), Generations.Contains(Generation));
	}
	Env.TestMatchesFreshBuild(TEXT("Loaded in reverse order"), Full);
	const FCustomNavPathResult Backward = Env.FindPath(TEXT("Loaded in reverse order"), Path);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Loaded in reverse order"), Backward, Path.Request);
	TestTrue(TEXT("Both orders give the same route"), Forward.Waypoints == Backward.Waypoints);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Duplicate loads share one bake and one publication, and each of them completes once
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeTileDuplicateTest, "CustomNavigation.Runtime.TileDuplicate", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileDuplicateTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("TileDuplicate"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center)))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey Tile = FCustomNavRuntimeTileScene::MakeKey(
		Runtime, FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center), FIntPoint(0, 0));
	const FCustomNavTileLoadRequest Load = FCustomNavRuntimeTileScene::MakeLoad(
		Tile, FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(Center));
	Env.GetGate().HoldBake(Key, Tile.Coord);
	const FCustomNavSubmitResult First = Runtime.SubmitTileLoad(Load);
	const FCustomNavRequestHandle FirstHandle = Env.TestAccepted(TEXT("First load"), First);
	TestTrue(TEXT("The first load is held"), Env.GetGate().WaitForHeldBake());
	const FCustomNavSubmitResult Duplicate = Runtime.SubmitTileLoad(Load);
	const FCustomNavRequestHandle DuplicateHandle = Env.TestAccepted(TEXT("Duplicate load"), Duplicate);
	TestEqual(TEXT("The duplicate targets the same generation"), Duplicate.Generation, First.Generation);
	FCustomNavTileLoadRequest Conflict = Load;
	++Conflict.InputRevision;
	Env.TestRefused(
		TEXT("A load with other input"), Runtime.SubmitTileLoad(Conflict), ECustomNavSubmitStatus::InvalidInput);
	Env.GetGate().ReleaseBakes();

	const TArray<FCustomNavRequestHandle> Handles = {FirstHandle, DuplicateHandle};
	const TArray<FCustomNavTileCompletion> Completions = Env.WaitForTiles(TEXT("Loads"), Handles);
	FCustomNavRuntimeBurst::TestOneResultEach(*this, TEXT("Loads"), Handles, Completions);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	if (!TestTrue(TEXT("The tile is published"), Mesh.IsValid()))
	{
		return false;
	}
	for (const FCustomNavTileCompletion& Completion : Completions)
	{
		Env.TestTile(TEXT("Load"), Completion, ECustomNavBuildStatus::Success);
		TestEqual(TEXT("Load: shares the publication"), Completion.Revision, Mesh->Revision);
		TestEqual(TEXT("Load: names the generation"), Completion.Generation, First.Generation);
		TestTrue(TEXT("Load: names the tile"), Completion.Key == Tile);
	}
	TestEqual(TEXT("The tile was baked once"), Env.GetGate().GetBakes().Num(), 1);

	// Once the tile is published a duplicate has nothing to wait for.
	const FCustomNavSubmitResult Late = Runtime.SubmitTileLoad(Load);
	const FCustomNavRequestHandle LateHandle = Env.TestAccepted(TEXT("Late duplicate"), Late);
	TestEqual(TEXT("Late duplicate: the region stays on its revision"), Late.Revision, Mesh->Revision);
	const FCustomNavTileCompletion LateCompletion = Env.WaitForTile(TEXT("Late duplicate"), LateHandle);
	Env.TestTile(TEXT("Late duplicate"), LateCompletion, ECustomNavBuildStatus::Success);
	TestEqual(TEXT("Late duplicate: on the same publication"), LateCompletion.Revision, Mesh->Revision);
	const FCustomNavSubmitResult SameUpdate =
		Runtime.SubmitTileUpdate(FCustomNavRuntimeTileScene::MakeUpdate(Load, First.Generation));
	const FCustomNavTileCompletion UpdateCompletion =
		Env.WaitForTile(TEXT("Update with the same input"), Env.TestAccepted(TEXT("Same update"), SameUpdate));
	Env.TestTile(TEXT("Update with the same input"), UpdateCompletion, ECustomNavBuildStatus::Success);
	TestTrue(TEXT("The mesh is still the first publication"), Runtime.GetCurrentMesh(Key) == Mesh);
	TestEqual(TEXT("Nothing was baked again"), Env.GetGate().GetBakes().Num(), 1);
	return true;
}

#endif
