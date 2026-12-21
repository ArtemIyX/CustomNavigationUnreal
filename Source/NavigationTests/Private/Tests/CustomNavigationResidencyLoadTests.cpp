// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Adjacent tiles loaded in either order make the same navmesh and the same route across their seam
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencyLoadOrderTest, "CustomNavigation.Residency.LoadOrder", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencyLoadOrderTest::RunTest(const FString& Parameters)
{
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FIntPoint& East = FCustomNavResidencyTestScene::East;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey WestFirst(TEXT("WestFirst"));
	const FCustomNavRegionKey MiddleFirst(TEXT("MiddleFirst"));
	const FCustomNavResidencyTestScene::FCoords AllTiles = {West, Middle, East};
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FCustomNavRegionMeshPtr Empty = Env.BuildRegion(
		FCustomNavResidencyTestScene::MakeRegion(WestFirst, Origin, FCustomNavResidencyTestScene::RowSize));
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("Before any load"), Empty, {});
	static_cast<void>(Env.BuildRegion(
		FCustomNavResidencyTestScene::MakeRegion(MiddleFirst, Origin, FCustomNavResidencyTestScene::RowSize)));

	FCustomNavResidencyTestScene::Apply(Env, TEXT("West first: west"),
		FCustomNavResidencyTestScene::MakeLoad(WestFirst, Origin, AllTiles, {West}), ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::Apply(Env, TEXT("West first: middle"),
		FCustomNavResidencyTestScene::MakeLoad(WestFirst, Origin, {}, {Middle}), ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Middle first: middle"),
		FCustomNavResidencyTestScene::MakeLoad(MiddleFirst, Origin, AllTiles, {Middle}),
		ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Middle first: west"),
		FCustomNavResidencyTestScene::MakeLoad(MiddleFirst, Origin, {}, {West}), ECustomNavBuildStatus::Success);

	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavRegionMeshPtr WestFirstMesh = Runtime.GetCurrentMesh(WestFirst);
	const FCustomNavRegionMeshPtr MiddleFirstMesh = Runtime.GetCurrentMesh(MiddleFirst);
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("West first"), WestFirstMesh, {West, Middle});
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("Middle first"), MiddleFirstMesh, {West, Middle});
	FCustomNavResidencyTestScene::TestSameMesh(*this, TEXT("Load order"), MiddleFirstMesh, WestFirstMesh);

	const FVector Start = FCustomNavResidencyTestScene::GetTileCenter(Origin, West);
	const FVector Goal = FCustomNavResidencyTestScene::GetTileCenter(Origin, Middle);
	const FCustomNavPathSubmission WestFirstPath = FCustomNavResidencyTestScene::MakePath(WestFirst, Start, Goal);
	const FCustomNavPathSubmission MiddleFirstPath = FCustomNavResidencyTestScene::MakePath(MiddleFirst, Start, Goal);
	const FCustomNavPathResult WestFirstRoute = Env.FindPath(TEXT("West first: route"), WestFirstPath);
	const FCustomNavPathResult MiddleFirstRoute = Env.FindPath(TEXT("Middle first: route"), MiddleFirstPath);
	FCustomNavPathTestChecks::TestCompleteRoute(
		*this, TEXT("West first: route"), WestFirstRoute, WestFirstPath.Request);
	FCustomNavPathTestChecks::TestCompleteRoute(
		*this, TEXT("Middle first: route"), MiddleFirstRoute, MiddleFirstPath.Request);
	TestTrue(TEXT("Both orders route alike"), WestFirstRoute.Waypoints == MiddleFirstRoute.Waypoints);
	TestFalse(TEXT("No worker ran on the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Unloading a tile cuts the routes through it, and loading it again restores them
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencyReloadTest, "CustomNavigation.Residency.Reload", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencyReloadTest::RunTest(const FString& Parameters)
{
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FIntPoint& East = FCustomNavResidencyTestScene::East;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("Reload"));
	const FCustomNavResidencyTestScene::FCoords AllTiles = {West, Middle, East};
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	static_cast<void>(
		Env.BuildRegion(FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyTestScene::RowSize)));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Load everything"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, AllTiles, AllTiles), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Loaded = Runtime.GetCurrentMesh(Key);
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("Loaded"), Loaded, AllTiles);
	const FCustomNavPathSubmission Across =
		FCustomNavResidencyTestScene::MakePath(Key, FCustomNavResidencyTestScene::GetTileCenter(Origin, West),
			FCustomNavResidencyTestScene::GetTileCenter(Origin, East));
	const FCustomNavPathResult Before = Env.FindPath(TEXT("Before the unload"), Across);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Before the unload"), Before, Across.Request);

	FCustomNavResidencyTestScene::Apply(Env, TEXT("Unload the middle"),
		FCustomNavResidencyTestScene::MakeUnload(Key, {Middle}), ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("Unloaded"), Runtime.GetCurrentMesh(Key), {West, East});
	const FCustomNavPathResult Cut = Env.FindPath(TEXT("Across the unloaded tile"), Across);
	TestEqual(TEXT("Across the unloaded tile: partial"), Cut.Status, ECustomNavPathStatus::Partial);
	const double WestSeamX = FCustomNavResidencyTestScene::GetSeamX(Origin, West);
	TestTrue(TEXT("Across the unloaded tile: ends before the seam"),
		!Cut.Waypoints.IsEmpty() && Cut.Waypoints.Last().X <= WestSeamX + FCustomNavTileTestEnv::CoreTolerance);

	FCustomNavResidencyTestScene::Apply(Env, TEXT("Load the middle again"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {Middle}), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Reloaded = Runtime.GetCurrentMesh(Key);
	FCustomNavResidencyTestScene::TestSameMesh(*this, TEXT("Reloaded"), Reloaded, Loaded);
	const FCustomNavPathResult After = Env.FindPath(TEXT("After the reload"), Across);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("After the reload"), After, Across.Request);
	TestTrue(TEXT("The reload restores the route"), After.Waypoints == Before.Waypoints);
	const FCustomNavTileInfo* const MiddleTile = Reloaded.IsValid() ? Reloaded->FindTile(Middle) : nullptr;
	const FCustomNavTileInfo* const OldMiddleTile = Loaded.IsValid() ? Loaded->FindTile(Middle) : nullptr;
	TestTrue(TEXT("The reloaded tile has a newer generation"),
		MiddleTile != nullptr && OldMiddleTile != nullptr && MiddleTile->Generation > OldMiddleTile->Generation);
	TestFalse(TEXT("No worker ran on the game thread"), Env.GetGate().HasUsedGameThread());

	TestTrue(TEXT("Region removed"), Runtime.RemoveRegion(Key));
	Env.TestNothingHeld(TEXT("After the region was removed"));
	TestEqual(TEXT("No resident tile is left"), Runtime.GetStats().NumResidentTiles, 0);
	return true;
}

#endif
