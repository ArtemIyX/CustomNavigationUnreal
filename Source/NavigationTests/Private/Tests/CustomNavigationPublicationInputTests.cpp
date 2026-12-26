// Created by Stalker7274

#include "Tests/CustomNavigationPublicationTestScene.h"
#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Tests/CustomNavigationTileGeometryTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// An edit of geometry that only pads the tile makes the finished candidate stale
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPublicationPaddingEditTest, "CustomNavigation.Publication.PaddingEdit", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPublicationPaddingEditTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("PaddingEdit"));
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
	Env.GetGate().HoldPublication();
	const FCustomNavRequestHandle WestChange = Env.TestAccepted(
		TEXT("Declare the west again"), Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(
											West, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West))));
	const FCustomNavPublicationTestScene::FCandidatePtr Candidate =
		FCustomNavPublicationTestScene::TakeCandidate(*this, Env);
	// It stays declared and only moves out of reach, so nothing but its revision tells that the bake read other input.
	FCustomNavTileGeometryRequest Moved = FCustomNavTileGeometryTestScene::MakeFloor(
		Middle, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, Middle));
	Moved.Geometry = {FCustomNavRuntimeTestScene::MakeBox(
		FCustomNavRuntimeTestScene::MakeObstacleBounds(FCustomNavResidencyTestScene::GetTileCenter(
			FCustomNavTileGeometryTestScene::GetOrigin(), FCustomNavResidencyTestScene::East)))};
	const FCustomNavSubmitResult Edit = Runtime.SubmitTileGeometry(Moved);
	const FCustomNavRequestHandle EditHandle = Env.TestAccepted(TEXT("Edit the padding"), Edit);
	TestFalse(TEXT("Nothing is current meanwhile"), Runtime.GetCurrentMesh(Key).IsValid());
	Env.GetGate().ReleasePublication();

	// Both declarations wait for the one publication that carries them.
	Env.TestTile(TEXT("West"), Env.WaitForTile(TEXT("West"), WestChange), ECustomNavBuildStatus::Success);
	Env.TestTile(TEXT("Middle"), Env.WaitForTile(TEXT("Middle"), EditHandle), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("The published tile was baked from the edited padding"),
		Mesh.IsValid() && Mesh->Tiles[0].InputContributors.Num() == 2
			&& Mesh->Tiles[0].InputContributors[1].InputRevision == Edit.InputRevision);
	FCustomNavPublicationTestScene::TestRefusedReplay(
		*this, Runtime, Key, Candidate, ECustomNavPublicationVerdict::OtherInput);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A bake names the load, the revisions and the contributors it was started for
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPublicationTokenTest, "CustomNavigation.Publication.Token", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPublicationTokenTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("Token"));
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
	const uint64 Padding = FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, Middle);
	const FCustomNavRequestHandle WestChange = FCustomNavTileGeometryTestScene::HoldChange(Env, West);
	const FCustomNavSubmitResult Edit =
		Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(Middle, Padding));
	const FCustomNavRequestHandle EditHandle = Env.TestAccepted(TEXT("Edit the padding"), Edit);
	TestTrue(TEXT("The west is baked again"), Env.GetGate().WaitForHeldBake());
	Env.GetGate().ReleaseBakes();
	Env.TestTile(TEXT("West"), Env.WaitForTile(TEXT("West"), WestChange), ECustomNavBuildStatus::Success);
	Env.TestTile(TEXT("Middle"), Env.WaitForTile(TEXT("Middle"), EditHandle), ECustomNavBuildStatus::Success);

	const TArray<FCustomNavBuildToken> Bakes = Env.GetGate().GetBakes();
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	if (!TestEqual(TEXT("The first bake, the cancelled one and its replacement"), Bakes.Num(), 3) || !Mesh.IsValid())
	{
		return false;
	}
	const FCustomNavBuildToken& Cancelled = Bakes[1];
	const FCustomNavBuildToken& Replacement = Bakes[2];
	TestEqual(TEXT("Same grid"), Replacement.GridRevision, West.GridRevision);
	TestEqual(TEXT("Same load"), Replacement.TileGeneration, Mesh->Tiles[0].Generation);
	TestTrue(TEXT("Padding edit advances the desired tile revision"),
		Cancelled.TileRevision != 0 && Replacement.TileRevision > Cancelled.TileRevision);
	const bool bHasContributors = Cancelled.InputContributors.Num() == 2 && Replacement.InputContributors.Num() == 2;
	TestTrue(TEXT("Each bake names the padding it read"),
		bHasContributors && Cancelled.InputContributors[1].InputRevision == Padding
			&& Replacement.InputContributors[1].InputRevision == Edit.InputRevision);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Geometry of a coordinate the bake never read makes the candidate stale once it reaches the tile
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavPublicationNewContributorTest, "CustomNavigation.Publication.NewContributor",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPublicationNewContributorTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("NewContributor"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FCustomNavTileKey East =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::East);
	Env.GetGate().HoldPublication();
	const FCustomNavRequestHandle WestChange = Env.TestAccepted(
		TEXT("Declare the west again"), Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(
											West, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West))));
	const FCustomNavPublicationTestScene::FCandidatePtr Candidate =
		FCustomNavPublicationTestScene::TakeCandidate(*this, Env);
	FCustomNavTileGeometryRequest Obstacle =
		FCustomNavTileGeometryTestScene::MakeFloor(East, FCustomNavTileGeometryTestScene::Undeclared);
	Obstacle.Geometry = {FCustomNavRuntimeTestScene::MakeBox(FCustomNavRuntimeTestScene::MakeObstacleBounds(
		FCustomNavResidencyTestScene::GetTileCenter(FCustomNavTileGeometryTestScene::GetOrigin(), West.Coord)))};
	const FCustomNavSubmitResult InsertionResult = Runtime.SubmitTileGeometry(Obstacle);
	const FCustomNavRequestHandle Insertion = Env.TestAccepted(TEXT("Declare an overhang"), InsertionResult);
	Env.GetGate().ReleasePublicationOnce();
	const FCustomNavPublicationTestScene::FCandidatePtr Later =
		FCustomNavPublicationTestScene::TakeCandidate(*this, Env);
	Env.GetGate().ReleasePublication();
	Env.TestTile(TEXT("West"), Env.WaitForTile(TEXT("West"), WestChange), ECustomNavBuildStatus::Success);
	Env.TestTile(TEXT("Overhang"), Env.WaitForTile(TEXT("Overhang"), Insertion), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("The new contributor is baked in"),
		Mesh.IsValid() && Mesh->Tiles[0].InputContributors.Num() == FCustomNavResidencyTestScene::RowTiles);
	FCustomNavPublicationTestScene::TestRefusedReplay(
		*this, Runtime, Key, Candidate, ECustomNavPublicationVerdict::OtherInput);
	const FCustomNavPublicationTestScene::FCandidatePtr Mixed =
		FCustomNavRuntime::ReplaceCandidateTileForTesting(Later, Candidate);
	FCustomNavPublicationTestScene::TestRefusedReplay(
		*this, Runtime, Key, Mixed, ECustomNavPublicationVerdict::OtherInput);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A declaration that reaches no tile of the candidate does not hold up its publication
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavPublicationUnrelatedInputTest, "CustomNavigation.Publication.UnrelatedInput",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPublicationUnrelatedInputTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("UnrelatedInput"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FCustomNavTileKey East =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::East);
	Env.GetGate().HoldPublication();
	const FCustomNavRequestHandle WestChange = Env.TestAccepted(
		TEXT("Declare the west again"), Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(
											West, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West))));
	const FCustomNavPublicationTestScene::FCandidatePtr Candidate =
		FCustomNavPublicationTestScene::TakeCandidate(*this, Env);
	const int32 NumBakes = Env.GetGate().GetBakes().Num();
	const FCustomNavRequestHandle Unrelated = Env.TestAccepted(TEXT("Declare the east"),
		Runtime.SubmitTileGeometry(
			FCustomNavTileGeometryTestScene::MakeFloor(East, FCustomNavTileGeometryTestScene::Undeclared)));
	const FCustomNavTileCompletion Completion = Env.WaitForTile(TEXT("East"), Unrelated);
	TestEqual(TEXT("It completes while the candidate is held"), Completion.Status, ECustomNavBuildStatus::Success);
	Env.GetGate().ReleasePublication();
	Env.TestTile(TEXT("West"), Env.WaitForTile(TEXT("West"), WestChange), ECustomNavBuildStatus::Success);
	TestTrue(TEXT("The candidate is published"), Runtime.GetCurrentMesh(Key).IsValid());
	TestEqual(TEXT("Nothing is baked again"), Env.GetGate().GetBakes().Num(), NumBakes);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A finished bake is kept when another tile changes and made again when its own input does
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPublicationBakedTileTest, "CustomNavigation.Publication.BakedTile", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPublicationBakedTileTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("BakedTile"));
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
	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Declare the east empty"),
		FCustomNavTileGeometryTestScene::MakeEmpty(East, FCustomNavTileGeometryTestScene::Undeclared),
		ECustomNavBuildStatus::Success);
	const int32 NumBakes = Env.GetGate().GetBakes().Num();
	Env.GetGate().HoldBakeResults();
	const FCustomNavRequestHandle Kept = Env.TestAccepted(
		TEXT("Declare the west again"), Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(
											West, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West))));
	TestTrue(TEXT("The finished bake is held"), Env.GetGate().WaitForHeldBakeResult());
	const FCustomNavRequestHandle Load = Env.TestAccepted(
		TEXT("Load the middle"), Runtime.SubmitTileLoad(FCustomNavTileGeometryTestScene::MakeLoad(Middle)));
	Env.GetGate().ReleaseBakeResults();
	Env.TestTile(TEXT("West"), Env.WaitForTile(TEXT("West"), Kept), ECustomNavBuildStatus::Success);
	Env.TestTile(TEXT("Middle"), Env.WaitForTile(TEXT("Middle"), Load), ECustomNavBuildStatus::Success);
	TestEqual(TEXT("Each tile was baked once"), Env.GetGate().GetBakes().Num(), NumBakes + 2);

	Env.GetGate().HoldBakeResults();
	const FCustomNavRequestHandle Stale = Env.TestAccepted(
		TEXT("Declare the west again"), Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(
											West, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West))));
	TestTrue(TEXT("The stale bake is held"), Env.GetGate().WaitForHeldBakeResult());
	const FCustomNavSubmitResult Edit = Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(
		Middle, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, Middle)));
	const FCustomNavRequestHandle EditHandle = Env.TestAccepted(TEXT("Edit the padding"), Edit);
	Env.GetGate().ReleaseBakeResults();
	Env.TestTile(TEXT("West again"), Env.WaitForTile(TEXT("West again"), Stale), ECustomNavBuildStatus::Success);
	Env.TestTile(TEXT("Padding"), Env.WaitForTile(TEXT("Padding"), EditHandle), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("The west was baked from the edited padding"),
		Mesh.IsValid() && Mesh->Tiles[0].Coord == West.Coord && Mesh->Tiles[0].InputContributors.Num() == 2
			&& Mesh->Tiles[0].InputContributors[1].InputRevision == Edit.InputRevision);
	return true;
}

#endif
