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
// Caller-driven regions refuse candidates of other padding and of an earlier load too
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPublicationCallerDrivenTest, "CustomNavigation.Publication.CallerDriven", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPublicationCallerDrivenTest::RunTest(const FString& Parameters)
{
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("CallerDriven"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	static_cast<void>(
		Env.BuildRegion(FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyTestScene::RowSize)));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Load the west"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West, Middle}, {West}), ECustomNavBuildStatus::Success);

	Env.GetGate().HoldPublication();
	const FCustomNavRequestHandle WestEdit = Env.TestAccepted(TEXT("Edit the west"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West}, {})));
	const FCustomNavPublicationTestScene::FCandidatePtr OldPadding =
		FCustomNavPublicationTestScene::TakeCandidate(*this, Env);
	const TArray<FCustomNavBuildToken> BeforePadding = Env.GetGate().GetBakes();
	const FCustomNavRequestHandle PaddingEdit = Env.TestAccepted(TEXT("Edit the padding"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {Middle}, {})));
	Env.GetGate().ReleasePublication();
	Env.TestBuild(
		TEXT("West edit"), Env.WaitForBuild(TEXT("West edit"), WestEdit), ECustomNavBuildStatus::Superseded, false);
	Env.TestBuild(TEXT("Padding edit"), Env.WaitForBuild(TEXT("Padding edit"), PaddingEdit),
		ECustomNavBuildStatus::Success, true);
	FCustomNavPublicationTestScene::TestRefusedReplay(
		*this, Runtime, Key, OldPadding, ECustomNavPublicationVerdict::OtherInput);
	const TArray<FCustomNavBuildToken> AfterPadding = Env.GetGate().GetBakes();
	TestTrue(TEXT("Caller-driven padding advances the tile revision"),
		!BeforePadding.IsEmpty() && AfterPadding.Num() > BeforePadding.Num()
			&& AfterPadding.Last().TileRevision > BeforePadding.Last().TileRevision);

	Env.GetGate().HoldPublication();
	const FCustomNavRequestHandle LastEdit = Env.TestAccepted(TEXT("Edit the west again"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West}, {})));
	const FCustomNavPublicationTestScene::FCandidatePtr OldLoad =
		FCustomNavPublicationTestScene::TakeCandidate(*this, Env);
	const FCustomNavRequestHandle Unload = Env.TestAccepted(
		TEXT("Unload"), Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeUnload(Key, {West})));
	const FCustomNavRequestHandle Reload = Env.TestAccepted(
		TEXT("Reload"), Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {West})));
	Env.GetGate().ReleasePublication();
	Env.TestBuild(
		TEXT("Last edit"), Env.WaitForBuild(TEXT("Last edit"), LastEdit), ECustomNavBuildStatus::Superseded, false);
	Env.TestBuild(TEXT("Unload"), Env.WaitForBuild(TEXT("Unload"), Unload), ECustomNavBuildStatus::Superseded, false);
	Env.TestBuild(TEXT("Reload"), Env.WaitForBuild(TEXT("Reload"), Reload), ECustomNavBuildStatus::Success, true);
	FCustomNavPublicationTestScene::TestRefusedReplay(
		*this, Runtime, Key, OldLoad, ECustomNavPublicationVerdict::OtherGeneration);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A cancel while the candidate waits ends its request once and frees the candidate
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPublicationCancelTest, "CustomNavigation.Publication.Cancel", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPublicationCancelTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("Cancel"));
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
	Env.GetGate().HoldPublication();
	const FCustomNavRequestHandle Load =
		Env.TestAccepted(TEXT("Load"), Runtime.SubmitTileLoad(FCustomNavTileGeometryTestScene::MakeLoad(Middle)));
	const FCustomNavPublicationTestScene::FCandidateWeakPtr Candidate =
		FCustomNavPublicationTestScene::TakeCandidate(*this, Env);
	TestTrue(TEXT("The load is cancelled"), Runtime.Cancel(Load));
	TestFalse(TEXT("It cannot be cancelled twice"), Runtime.Cancel(Load));
	// Nobody waits for the withdrawal, so a duplicate load of the west tells when it is published.
	const FCustomNavRequestHandle Rest =
		Env.TestAccepted(TEXT("Rest"), Runtime.SubmitTileLoad(FCustomNavTileGeometryTestScene::MakeLoad(West)));
	Env.GetGate().ReleasePublication();

	Env.TestTile(TEXT("Load"), Env.WaitForTile(TEXT("Load"), Load), ECustomNavBuildStatus::Cancelled);
	Env.TestTile(TEXT("Rest"), Env.WaitForTile(TEXT("Rest"), Rest), ECustomNavBuildStatus::Success);
	TArray<FCustomNavRequestHandle> Collected = {Load};
	TArray<FCustomNavTileCompletion> Completions;
	Runtime.CollectTiles(Collected, Completions);
	TestTrue(TEXT("There is no second result"), Completions.IsEmpty());
	TestTrue(TEXT("The refused candidate is freed"), FCustomNavPublicationTestScene::WaitForRelease(Candidate));
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("After the cancel"), Runtime.GetCurrentMesh(Key), {West.Coord});
	TestTrue(TEXT("Region removed"), Runtime.RemoveRegion(Key));
	TestTrue(TEXT("Its input is given back"), Env.WaitForGeometryRelease(TEXT("Removed region")));
	Env.TestNothingHeld(TEXT("After the region was removed"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A bake that fails for current input ends its request once, with the reason; one for old input says nothing
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPublicationFailureTest, "CustomNavigation.Publication.Failure", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPublicationFailureTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("Failure"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FBox WestBounds =
		FCustomNavResidencyTestScene::GetTileBounds(FCustomNavTileGeometryTestScene::GetOrigin(), West.Coord);
	FCustomNavTileGeometryRequest Broken = FCustomNavTileGeometryTestScene::MakeFloor(
		West, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West));
	Broken.Geometry.Add(FCustomNavRuntimeTestScene::MakeBrokenBox(WestBounds));
	const FCustomNavSubmitResult Failing = Runtime.SubmitTileGeometry(Broken);
	const FCustomNavRequestHandle FailingHandle = Env.TestAccepted(TEXT("Broken"), Failing);
	const FCustomNavTileCompletion Failure = Env.WaitForTile(TEXT("Broken"), FailingHandle);
	Env.TestTile(TEXT("Broken"), Failure, ECustomNavBuildStatus::InvalidInput);
	TestTrue(
		TEXT("The failure names its tile"), Failure.Diagnostics.Contains(ECustomNavDiagnosticCode::TileBuildFailed));
	TArray<FCustomNavRequestHandle> Collected = {FailingHandle};
	TArray<FCustomNavTileCompletion> Completions;
	Runtime.CollectTiles(Collected, Completions);
	TestTrue(TEXT("There is no second result"), Completions.IsEmpty());
	TestFalse(TEXT("A failed build publishes nothing"), Runtime.GetCurrentMesh(Key).IsValid());

	Broken.ExpectedInputRevision = Failing.InputRevision;
	Env.GetGate().HoldBakeResults();
	const FCustomNavSubmitResult BrokenAgain = Runtime.SubmitTileGeometry(Broken);
	const FCustomNavRequestHandle BrokenHandle = Env.TestAccepted(TEXT("Broken again"), BrokenAgain);
	TestTrue(TEXT("The failed bake is held"), Env.GetGate().WaitForHeldBakeResult());
	const FCustomNavRequestHandle Repair = Env.TestAccepted(TEXT("Repair"),
		Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(West, BrokenAgain.InputRevision)));
	Env.GetGate().ReleaseBakeResults();
	const FCustomNavTileCompletion Obsolete = Env.WaitForTile(TEXT("Broken again"), BrokenHandle);
	Env.TestTile(TEXT("Broken again"), Obsolete, ECustomNavBuildStatus::Superseded);
	TestFalse(TEXT("An obsolete failure is not reported"),
		Obsolete.Diagnostics.Contains(ECustomNavDiagnosticCode::TileBuildFailed));
	Env.TestTile(TEXT("Repair"), Env.WaitForTile(TEXT("Repair"), Repair), ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("Repaired"), Runtime.GetCurrentMesh(Key), {West.Coord});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPublicationRetryCurrentTest, "CustomNavigation.Publication.RetryCurrent", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPublicationRetryCurrentTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("RetryCurrent"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const int32 NumBakes = Env.GetGate().GetBakes().Num();
	Env.GetGate().HoldPublication();
	Env.GetGate().RejectNextCandidate();
	const FCustomNavRequestHandle Handle =
		Env.TestAccepted(TEXT("Edit"), Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(
										   West, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West))));
	FCustomNavPublicationTestScene::FCandidatePtr Candidate = FCustomNavPublicationTestScene::TakeCandidate(*this, Env);
	if (!TestTrue(TEXT("Candidate is held"), Candidate.IsValid()))
	{
		Env.GetGate().ReleasePublication();
		return false;
	}
	const FCustomNavPublicationTestScene::FCandidateWeakPtr WeakCandidate = Candidate;
	Candidate.Reset();
	Env.GetGate().ReleasePublication();
	Env.TestTile(TEXT("Retried edit"), Env.WaitForTile(TEXT("Retried edit"), Handle), ECustomNavBuildStatus::Success);
	TestEqual(TEXT("The rejected tile was baked again"), Env.GetGate().GetBakes().Num(), NumBakes + 2);
	TArray<FCustomNavRequestHandle> Handles = {Handle};
	TArray<FCustomNavTileCompletion> Completions;
	Runtime.CollectTiles(Handles, Completions);
	TestTrue(TEXT("The request finishes once"), Completions.IsEmpty());
	TestTrue(TEXT("The rejected candidate is released"), FCustomNavPublicationTestScene::WaitForRelease(WeakCandidate));
	return true;
}

#endif
