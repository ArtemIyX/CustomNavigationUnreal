// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A bake paused for one incarnation of a tile cannot publish after the tile was unloaded and loaded again
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencyGenerationTest, "CustomNavigation.Residency.Generation", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencyGenerationTest::RunTest(const FString& Parameters)
{
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FIntPoint& East = FCustomNavResidencyTestScene::East;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("Generation"));
	const FCustomNavRegionKey Fresh(TEXT("Fresh"));
	const FCustomNavResidencyTestScene::FCoords AllTiles = {West, Middle, East};
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	FCustomNavRuntimeTestGate& Gate = Env.GetGate();
	static_cast<void>(
		Env.BuildRegion(FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyTestScene::RowSize)));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Load the west"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, AllTiles, {West}), ECustomNavBuildStatus::Success);

	// The gate holds every bake of the middle tile, so the reload waits too and cannot overtake the unload.
	Gate.HoldBake(Key, Middle);
	const FCustomNavRequestHandle First = Env.TestAccepted(TEXT("First load"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {Middle})));
	TestTrue(TEXT("The first load is paused in its bake"), Gate.WaitForHeldBake());
	const FCustomNavRequestHandle Unload = Env.TestAccepted(
		TEXT("Unload"), Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeUnload(Key, {Middle})));
	const FCustomNavSubmitResult ReloadResult =
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {Middle}));
	const FCustomNavRequestHandle Reload = Env.TestAccepted(TEXT("Reload"), ReloadResult);
	TestTrue(TEXT("The reload is paused in its bake"), Gate.WaitForHeldBake());
	Gate.ReleaseBakes();

	Env.TestBuild(
		TEXT("First load"), Env.WaitForBuild(TEXT("First load"), First), ECustomNavBuildStatus::Superseded, false);
	// The unload may publish before the reload arrives; either way it is not the region's state any more.
	const FCustomNavBuildCompletion UnloadCompletion = Env.WaitForBuild(TEXT("Unload"), Unload);
	TestTrue(TEXT("Unload: finished"), UnloadCompletion.Status == ECustomNavBuildStatus::Superseded
										   || UnloadCompletion.Status == ECustomNavBuildStatus::Success);
	TestFalse(TEXT("Unload: no longer current"), UnloadCompletion.bIsCurrent);
	Env.TestBuild(TEXT("Reload"), Env.WaitForBuild(TEXT("Reload"), Reload), ECustomNavBuildStatus::Success, true);

	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("After the reload"), Mesh, {West, Middle});
	const FCustomNavTileInfo* const MiddleTile = Mesh.IsValid() ? Mesh->FindTile(Middle) : nullptr;
	TestTrue(TEXT("The middle tile belongs to the reload"),
		MiddleTile != nullptr && MiddleTile->Generation == ReloadResult.Revision);
	static_cast<void>(Env.BuildRegion(
		FCustomNavResidencyTestScene::MakeRegion(Fresh, Origin, FCustomNavResidencyTestScene::RowSize)));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Fresh"),
		FCustomNavResidencyTestScene::MakeLoad(Fresh, Origin, AllTiles, {West, Middle}),
		ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::TestSameMesh(
		*this, TEXT("Against a fresh region"), Mesh, Runtime.GetCurrentMesh(Fresh));
	TestEqual(TEXT("Resident tiles are counted once"), Runtime.GetStats().NumResidentTiles, 4);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Failed and cancelled builds publish nothing, and the next build makes the whole resident set again
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencyFailedBuildTest, "CustomNavigation.Residency.FailedBuild", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencyFailedBuildTest::RunTest(const FString& Parameters)
{
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FIntPoint& East = FCustomNavResidencyTestScene::East;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("FailedBuild"));
	const FCustomNavRegionKey Fresh(TEXT("Fresh"));
	const FCustomNavResidencyTestScene::FCoords AllTiles = {West, Middle, East};
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	static_cast<void>(
		Env.BuildRegion(FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyTestScene::RowSize)));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Load the west and middle"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, AllTiles, {West, Middle}), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Good = Runtime.GetCurrentMesh(Key);
	const FCustomNavPathSubmission Path =
		FCustomNavResidencyTestScene::MakePath(Key, FCustomNavResidencyTestScene::GetTileCenter(Origin, West),
			FCustomNavResidencyTestScene::GetTileCenter(Origin, Middle));

	// Only the middle tile reads the east coordinate, so the west tile alone would bake; nothing may be published.
	FCustomNavTileGeometry Broken = FCustomNavResidencyTestScene::MakeFloor(Origin, East);
	Broken.Geometry.Add(
		FCustomNavRuntimeTestScene::MakeBrokenBox(FCustomNavResidencyTestScene::GetTileBounds(Origin, East)));
	FCustomNavTileResidencyRequest BreakEast = FCustomNavResidencyTestScene::MakeRequest(Key);
	BreakEast.SetGeometry.Add(Broken);
	const FCustomNavBuildCompletion Failure =
		FCustomNavResidencyTestScene::Apply(Env, TEXT("Broken input"), BreakEast, ECustomNavBuildStatus::InvalidInput);
	TestTrue(
		TEXT("The failed tile is reported"), Failure.Diagnostics.Contains(ECustomNavDiagnosticCode::TileBuildFailed));
	TestFalse(TEXT("A failed build publishes nothing"), Runtime.GetCurrentMesh(Key).IsValid());
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("After the failure"),
		Env.FindPath(TEXT("After the failure"), Path), ECustomNavPathStatus::MeshUnavailable);
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Repair"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {East}, {}), ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::TestSameMesh(*this, TEXT("Repaired"), Runtime.GetCurrentMesh(Key), Good);

	Env.GetGate().HoldBake(Key, East);
	const FCustomNavRequestHandle Cancelled = Env.TestAccepted(TEXT("Load the east"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {East})));
	TestTrue(TEXT("The load is paused in its bake"), Env.GetGate().WaitForHeldBake());
	TestTrue(TEXT("The load is cancelled"), Runtime.Cancel(Cancelled));
	Env.TestBuild(TEXT("Cancelled load"), Env.WaitForBuild(TEXT("Cancelled load"), Cancelled),
		ECustomNavBuildStatus::Cancelled, true);
	TestFalse(TEXT("A cancelled build publishes nothing"), Runtime.GetCurrentMesh(Key).IsValid());
	Env.GetGate().ReleaseBakes();

	// A cancel gives up the build, not the residency change, so an empty request builds every resident tile.
	FCustomNavResidencyTestScene::Apply(
		Env, TEXT("Rebuild"), FCustomNavResidencyTestScene::MakeRequest(Key), ECustomNavBuildStatus::Success);
	static_cast<void>(Env.BuildRegion(
		FCustomNavResidencyTestScene::MakeRegion(Fresh, Origin, FCustomNavResidencyTestScene::RowSize)));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Fresh"),
		FCustomNavResidencyTestScene::MakeLoad(Fresh, Origin, AllTiles, AllTiles), ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::TestSameMesh(
		*this, TEXT("Rebuilt against a fresh region"), Runtime.GetCurrentMesh(Key), Runtime.GetCurrentMesh(Fresh));
	TestTrue(TEXT("Region removed"), Runtime.RemoveRegion(Key));
	TestTrue(TEXT("Fresh region removed"), Runtime.RemoveRegion(Fresh));
	Env.TestNothingHeld(TEXT("After the regions were removed"));
	return true;
}

#endif
