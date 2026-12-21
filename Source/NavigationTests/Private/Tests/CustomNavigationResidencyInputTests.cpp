// Created by Stalker7274

#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationSpatialTestClient.h"
#include "Tests/CustomNavigationSpatialTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Neighbour input pads a resident tile's bake without making the neighbour queryable, and empty input is not padding
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencyPaddingTest, "CustomNavigation.Residency.Padding", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencyPaddingTest::RunTest(const FString& Parameters)
{
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Padded(TEXT("Padded"));
	const FCustomNavRegionKey Bare(TEXT("Bare"));
	const double SeamX = FCustomNavResidencyTestScene::GetSeamX(Origin, West);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	static_cast<void>(Env.BuildRegion(
		FCustomNavResidencyTestScene::MakeRegion(Padded, Origin, FCustomNavResidencyTestScene::RowSize)));
	static_cast<void>(
		Env.BuildRegion(FCustomNavResidencyTestScene::MakeRegion(Bare, Origin, FCustomNavResidencyTestScene::RowSize)));

	const FCustomNavBuildCompletion Load = FCustomNavResidencyTestScene::Apply(Env, TEXT("West with a floor beside it"),
		FCustomNavResidencyTestScene::MakeLoad(Padded, Origin, {West, Middle}, {West}), ECustomNavBuildStatus::Success);
	FCustomNavTileResidencyRequest BareLoad = FCustomNavResidencyTestScene::MakeLoad(Bare, Origin, {West}, {West});
	BareLoad.SetGeometry.Add(FCustomNavResidencyTestScene::MakeEmpty(Middle));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("West next to nothing"), BareLoad, ECustomNavBuildStatus::Success);

	const FCustomNavRegionMeshPtr PaddedMesh = Runtime.GetCurrentMesh(Padded);
	const FCustomNavRegionMeshPtr BareMesh = Runtime.GetCurrentMesh(Bare);
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("Padded"), PaddedMesh, {West});
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("Bare"), BareMesh, {West});
	if (!PaddedMesh.IsValid() || !BareMesh.IsValid())
	{
		return false;
	}
	TestTrue(TEXT("The floor beside the tile keeps it walkable up to the seam"),
		PaddedMesh->MeshBounds.Max.X >= SeamX - FCustomNavTileTestEnv::CoreTolerance);
	TestTrue(TEXT("Empty input beside the tile erodes it at the seam"),
		BareMesh->MeshBounds.Max.X <= SeamX - FCustomNavTileTestEnv::CellSize);
	const FCustomNavTileInfo* const WestTile = PaddedMesh->FindTile(West);
	TestTrue(TEXT("The tile carries the revision that loaded it and set its input"),
		WestTile != nullptr && WestTile->Generation == Load.Revision && WestTile->InputRevision == Load.Revision);

	const FCustomNavSpatialTestClient Client(*this, Runtime);
	const FVector MiddleCenter = FCustomNavResidencyTestScene::GetTileCenter(Origin, Middle);
	const FCustomNavProjectionResult OnPadding =
		Client.Project(TEXT("On the padding"), FCustomNavSpatialTestScene::MakeProjection(Padded, MiddleCenter));
	TestEqual(TEXT("The padding is not queryable"), OnPadding.Status, ECustomNavQueryStatus::Unloaded);

	// Emptying the padding later has to reach the resident tile that read it.
	FCustomNavTileResidencyRequest Emptied = FCustomNavResidencyTestScene::MakeRequest(Padded);
	Emptied.SetGeometry.Add(FCustomNavResidencyTestScene::MakeEmpty(Middle));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Empty the padding"), Emptied, ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::TestSameMesh(
		*this, TEXT("Emptied padding"), Runtime.GetCurrentMesh(Padded), BareMesh);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A tile cannot become or stay resident while a coordinate it reads has no input
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencyMissingInputTest, "CustomNavigation.Residency.MissingInput", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencyMissingInputTest::RunTest(const FString& Parameters)
{
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FIntPoint& East = FCustomNavResidencyTestScene::East;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("MissingInput"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	static_cast<void>(
		Env.BuildRegion(FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyTestScene::RowSize)));

	const FCustomNavSubmitResult Unpadded =
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West}, {West}));
	Env.TestRefused(TEXT("West without input beside it"), Unpadded, ECustomNavSubmitStatus::MissingInput);
	TestTrue(TEXT("West without input beside it: names the missing input"),
		Unpadded.Diagnostics.Contains(ECustomNavDiagnosticCode::TileInputMissing));
	TestEqual(TEXT("A refused load makes nothing resident"), Runtime.GetStats().NumResidentTiles, 0);
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("After the refusal"), Runtime.GetCurrentMesh(Key), {});

	FCustomNavResidencyTestScene::Apply(Env, TEXT("Load both ends"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West, Middle, East}, {West, East}),
		ECustomNavBuildStatus::Success);
	FCustomNavTileResidencyRequest RemoveMiddle = FCustomNavResidencyTestScene::MakeRequest(Key);
	RemoveMiddle.RemoveGeometry.Add(Middle);
	const FCustomNavSubmitResult StillRead = Runtime.SubmitTileResidency(RemoveMiddle);
	Env.TestRefused(TEXT("Removing input that resident tiles read"), StillRead, ECustomNavSubmitStatus::MissingInput);
	TestEqual(TEXT("Both readers are named"), StillRead.Diagnostics.ErrorCount, 2);
	FCustomNavResidencyTestScene::TestTiles(
		*this, TEXT("After the refused removal"), Runtime.GetCurrentMesh(Key), {West, East});

	// Unloading the readers in the same request frees the input they read.
	FCustomNavTileResidencyRequest Release = FCustomNavResidencyTestScene::MakeUnload(Key, {West, East});
	Release.RemoveGeometry = {West, Middle, East};
	FCustomNavResidencyTestScene::Apply(
		Env, TEXT("Unload and remove together"), Release, ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("Released"), Runtime.GetCurrentMesh(Key), {});
	TestTrue(TEXT("Region removed"), Runtime.RemoveRegion(Key));
	Env.TestNothingHeld(TEXT("After the region was removed"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Changing input rebakes exactly the resident tiles that read it
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencySeamInputTest, "CustomNavigation.Residency.SeamInput", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencySeamInputTest::RunTest(const FString& Parameters)
{
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FIntPoint& East = FCustomNavResidencyTestScene::East;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("SeamInput"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	static_cast<void>(
		Env.BuildRegion(FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyTestScene::RowSize)));
	const FCustomNavBuildCompletion Load = FCustomNavResidencyTestScene::Apply(Env, TEXT("Load both ends"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West, Middle, East}, {West, East}),
		ECustomNavBuildStatus::Success);

	const FCustomNavBuildCompletion Changed = FCustomNavResidencyTestScene::Apply(Env, TEXT("Change the middle"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {Middle}, {}), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr AfterChange = Runtime.GetCurrentMesh(Key);
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("After the change"), AfterChange, {West, East});
	if (!AfterChange.IsValid())
	{
		return false;
	}
	TestEqual(TEXT("Both readers were rebaked"), AfterChange->NumRebuiltTiles(), 2);
	for (const FCustomNavTileInfo& Tile : AfterChange->Tiles)
	{
		TestEqual(TEXT("A reader carries the new input revision"), Tile.InputRevision, Changed.Revision);
		TestEqual(TEXT("A reader keeps its generation"), Tile.Generation, Load.Revision);
	}

	FCustomNavResidencyTestScene::Apply(Env, TEXT("Unload the east"),
		FCustomNavResidencyTestScene::MakeUnload(Key, {East}), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr WestOnly = Runtime.GetCurrentMesh(Key);
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("West only"), WestOnly, {West});
	if (!WestOnly.IsValid())
	{
		return false;
	}
	TestEqual(TEXT("Unloading a tile does not rebake the others"), WestOnly->NumRebuiltTiles(), 0);

	// The east coordinate is read only by the middle and east tiles, and neither is resident.
	const FCustomNavBuildCompletion Unread = FCustomNavResidencyTestScene::Apply(Env, TEXT("Change unread input"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {East}, {}), ECustomNavBuildStatus::Success);
	TestTrue(TEXT("Unread input keeps the published mesh"), Runtime.GetCurrentMesh(Key) == WestOnly);
	TestEqual(TEXT("Unread input keeps the published revision"), Unread.Revision, WestOnly->Revision);

	const FCustomNavBuildCompletion Reload = FCustomNavResidencyTestScene::Apply(Env, TEXT("Load the east again"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {East}), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Reloaded = Runtime.GetCurrentMesh(Key);
	const FCustomNavTileInfo* const EastTile = Reloaded.IsValid() ? Reloaded->FindTile(East) : nullptr;
	TestTrue(TEXT("The reloaded tile reads the input set while it was unloaded"),
		EastTile != nullptr && EastTile->InputRevision > Changed.Revision && EastTile->InputRevision < Reload.Revision);
	TestTrue(TEXT("The reloaded tile has the reload's generation"),
		EastTile != nullptr && EastTile->Generation == Reload.Revision);
	return true;
}

#endif
