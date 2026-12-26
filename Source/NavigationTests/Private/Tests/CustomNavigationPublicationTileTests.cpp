// Created by Stalker7274

#include "Tests/CustomNavigationPublicationTestScene.h"
#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Tests/CustomNavigationRuntimeTileScene.h"
#include "Tests/CustomNavigationTileGeometryTestScene.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A candidate of an earlier load of a tile cannot publish after the tile was unloaded and loaded again
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPublicationReloadTest, "CustomNavigation.Publication.Reload", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPublicationReloadTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("Reload"));
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(Region))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey Tile = FCustomNavRuntimeTileScene::MakeKey(Runtime, Region, FIntPoint(0, 0));
	// The same input both times, so nothing but the load tells the two apart.
	const FCustomNavTileLoadRequest Load = FCustomNavRuntimeTileScene::MakeLoad(
		Tile, FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(Center));
	Env.GetGate().HoldPublication();
	const FCustomNavSubmitResult First = Runtime.SubmitTileLoad(Load);
	const FCustomNavRequestHandle FirstHandle = Env.TestAccepted(TEXT("First load"), First);
	const FCustomNavPublicationTestScene::FCandidatePtr Candidate =
		FCustomNavPublicationTestScene::TakeCandidate(*this, Env);
	const FCustomNavRequestHandle Unload = Env.TestAccepted(
		TEXT("Unload"), Runtime.SubmitTileUnload(FCustomNavRuntimeTileScene::MakeUnload(Tile, First.Generation)));
	const FCustomNavSubmitResult Second = Runtime.SubmitTileLoad(Load);
	const FCustomNavRequestHandle SecondHandle = Env.TestAccepted(TEXT("Second load"), Second);
	TestTrue(TEXT("The second load is another generation"), Second.Generation > First.Generation);
	Env.GetGate().ReleasePublication();

	Env.TestTile(
		TEXT("First load"), Env.WaitForTile(TEXT("First load"), FirstHandle), ECustomNavBuildStatus::Superseded);
	Env.TestTile(TEXT("Unload"), Env.WaitForTile(TEXT("Unload"), Unload), ECustomNavBuildStatus::Superseded);
	Env.TestTile(
		TEXT("Second load"), Env.WaitForTile(TEXT("Second load"), SecondHandle), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("The second load is published"),
		Mesh.IsValid() && Mesh->Tiles.Num() == 1 && Mesh->Tiles[0].Generation == Second.Generation);
	FCustomNavPublicationTestScene::TestRefusedReplay(
		*this, Runtime, Key, Candidate, ECustomNavPublicationVerdict::OtherGeneration);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// An unloaded tile stays out of the navmesh when a candidate that holds it arrives late
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPublicationUnloadTest, "CustomNavigation.Publication.Unload", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPublicationUnloadTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("Unload"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FCustomNavRegionMeshPtr Published = Runtime.GetCurrentMesh(Key);
	if (!TestTrue(TEXT("The west is published"), Published.IsValid() && Published->Tiles.Num() == 1))
	{
		return false;
	}
	const uint64 Generation = Published->Tiles[0].Generation;
	Env.GetGate().HoldPublication();
	const FCustomNavRequestHandle WestChange = Env.TestAccepted(
		TEXT("Declare the west again"), Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(
											West, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West))));
	const FCustomNavPublicationTestScene::FCandidatePtr Candidate =
		FCustomNavPublicationTestScene::TakeCandidate(*this, Env);
	const FCustomNavRequestHandle Unload = Env.TestAccepted(
		TEXT("Unload"), Runtime.SubmitTileUnload(FCustomNavRuntimeTileScene::MakeUnload(West, Generation)));
	Env.GetGate().ReleasePublication();
	static_cast<void>(Env.WaitForTiles(TEXT("Both changes"), {WestChange, Unload}));
	TestFalse(TEXT("No tile is left to publish"), Runtime.GetCurrentMesh(Key).IsValid());
	FCustomNavPublicationTestScene::TestRefusedReplay(
		*this, Runtime, Key, Candidate, ECustomNavPublicationVerdict::OtherGeneration);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The caller may reuse an input revision for other geometry; the older candidate still cannot publish
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavPublicationRepeatedInputTest,
	"CustomNavigation.Publication.RepeatedInputRevision", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPublicationRepeatedInputTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("RepeatedInput"));
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(Region))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey Tile = FCustomNavRuntimeTileScene::MakeKey(Runtime, Region, FIntPoint(0, 0));
	const FCustomNavTileLoadRequest Load = FCustomNavRuntimeTileScene::MakeLoad(
		Tile, FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(Center));
	const uint64 Generation = Env.LoadTile(Load);
	const FCustomNavRegionMeshPtr Clear = Runtime.GetCurrentMesh(Key);
	FCustomNavTileUpdateRequest Blocked = FCustomNavRuntimeTileScene::MakeUpdate(Load, Generation);
	++Blocked.InputRevision;
	Blocked.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(
		FCustomNavRuntimeTestScene::MakeObstacleBounds(FCustomNavTileTestEnv::GetTileCenter(Center, Tile.Coord))));
	FCustomNavTileUpdateRequest Between = FCustomNavRuntimeTileScene::MakeUpdate(Load, Generation);
	FCustomNavTileUpdateRequest Repeated = Between;
	Repeated.InputRevision = Blocked.InputRevision;

	Env.GetGate().HoldPublication();
	const FCustomNavRequestHandle BlockedHandle = Env.TestAccepted(TEXT("Blocked"), Runtime.SubmitTileUpdate(Blocked));
	const FCustomNavPublicationTestScene::FCandidatePtr Candidate =
		FCustomNavPublicationTestScene::TakeCandidate(*this, Env);
	const FCustomNavRequestHandle BetweenHandle = Env.TestAccepted(TEXT("Between"), Runtime.SubmitTileUpdate(Between));
	const FCustomNavRequestHandle RepeatedHandle =
		Env.TestAccepted(TEXT("Repeated"), Runtime.SubmitTileUpdate(Repeated));
	Env.GetGate().ReleasePublication();
	Env.TestTile(TEXT("Blocked"), Env.WaitForTile(TEXT("Blocked"), BlockedHandle), ECustomNavBuildStatus::Superseded);
	Env.TestTile(TEXT("Between"), Env.WaitForTile(TEXT("Between"), BetweenHandle), ECustomNavBuildStatus::Superseded);
	Env.TestTile(TEXT("Repeated"), Env.WaitForTile(TEXT("Repeated"), RepeatedHandle), ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::TestSameMesh(*this, TEXT("The last input"), Runtime.GetCurrentMesh(Key), Clear);
	FCustomNavPublicationTestScene::TestRefusedReplay(
		*this, Runtime, Key, Candidate, ECustomNavPublicationVerdict::OtherTileRevision);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A candidate whose tiles are all current cannot replace a navmesh that has one more
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPublicationTileSetTest, "CustomNavigation.Publication.TileSet", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPublicationTileSetTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("TileSet"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FCustomNavTileKey Middle =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::Middle);
	const FCustomNavTileKey East =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::East);
	Env.GetGate().HoldPublication();
	const FCustomNavRequestHandle WestChange = Env.TestAccepted(
		TEXT("Declare the west again"), Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(
											West, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West))));
	const FCustomNavPublicationTestScene::FCandidatePtr Candidate =
		FCustomNavPublicationTestScene::TakeCandidate(*this, Env);
	Env.GetGate().ReleasePublication();
	Env.TestTile(TEXT("West"), Env.WaitForTile(TEXT("West"), WestChange), ECustomNavBuildStatus::Success);
	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Declare the east empty"),
		FCustomNavTileGeometryTestScene::MakeEmpty(East, FCustomNavTileGeometryTestScene::Undeclared),
		ECustomNavBuildStatus::Success);
	TestTrue(TEXT("The middle is loaded"), Env.LoadTile(FCustomNavTileGeometryTestScene::MakeLoad(Middle)) != 0);
	FCustomNavPublicationTestScene::TestRefusedReplay(
		*this, Runtime, Key, Candidate, ECustomNavPublicationVerdict::OtherTileSet);
	Env.GetGate().HoldPublication();
	const FCustomNavRequestHandle Edit =
		Env.TestAccepted(TEXT("Edit west"), Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(West,
												FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West))));
	const FCustomNavPublicationTestScene::FCandidatePtr Both =
		FCustomNavPublicationTestScene::TakeCandidate(*this, Env);
	Env.GetGate().ReleasePublication();
	Env.TestTile(TEXT("Edit west"), Env.WaitForTile(TEXT("Edit west"), Edit), ECustomNavBuildStatus::Success);
	const FCustomNavPublicationTestScene::FCandidatePtr Duplicate =
		FCustomNavRuntime::DuplicateCandidateTileForTesting(Both);
	if (TestTrue(TEXT("Candidate contains two tiles"), Duplicate.IsValid()))
	{
		FCustomNavPublicationTestScene::TestRefusedReplay(
			*this, Runtime, Key, Duplicate, ECustomNavPublicationVerdict::OtherTileSet);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A candidate cannot publish into a region that was submitted again
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPublicationGridTest, "CustomNavigation.Publication.Grid", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPublicationGridTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("Grid"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	Env.GetGate().HoldPublication();
	const FCustomNavRequestHandle WestChange = Env.TestAccepted(
		TEXT("Declare the west again"), Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(
											West, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West))));
	const FCustomNavPublicationTestScene::FCandidatePtr Candidate =
		FCustomNavPublicationTestScene::TakeCandidate(*this, Env);
	TestTrue(
		TEXT("The region is submitted again"), Env.SetUpStreaming(FCustomNavTileGeometryTestScene::MakeRegion(Key)));
	Env.GetGate().ReleasePublication();
	Env.TestTile(TEXT("West"), Env.WaitForTile(TEXT("West"), WestChange), ECustomNavBuildStatus::Superseded);
	FCustomNavPublicationTestScene::TestRefusedReplay(
		*this, Runtime, Key, Candidate, ECustomNavPublicationVerdict::OtherGrid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavPublicationEmptyCandidateTest, "CustomNavigation.Publication.EmptyCandidate",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPublicationEmptyCandidateTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("EmptyCandidate"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	if (!TestTrue(TEXT("West is loaded"), Mesh.IsValid() && Mesh->Tiles.Num() == 1))
	{
		return false;
	}
	Env.GetGate().HoldPublication();
	const FCustomNavRequestHandle Unload = Env.TestAccepted(TEXT("Unload"),
		Runtime.SubmitTileUnload(FCustomNavRuntimeTileScene::MakeUnload(West, Mesh->Tiles[0].Generation)));
	const FCustomNavPublicationTestScene::FCandidatePtr Candidate =
		FCustomNavPublicationTestScene::TakeCandidate(*this, Env);
	TestTrue(TEXT("Empty completed candidate has no mesh or tiles"),
		FCustomNavRuntime::IsEmptyCandidateForTesting(Candidate));
	Env.GetGate().ReleasePublication();
	Env.TestTile(TEXT("Unload"), Env.WaitForTile(TEXT("Unload"), Unload), ECustomNavBuildStatus::NoGeometry);
	TestFalse(TEXT("Empty candidate leaves no mesh"), Runtime.GetCurrentMesh(Key).IsValid());
	TestTrue(TEXT("West is loaded again"), Env.LoadTile(FCustomNavTileGeometryTestScene::MakeLoad(West)) != 0);
	FCustomNavPublicationTestScene::TestRefusedReplay(
		*this, Runtime, Key, Candidate, ECustomNavPublicationVerdict::OtherTileSet);
	return true;
}

#endif
