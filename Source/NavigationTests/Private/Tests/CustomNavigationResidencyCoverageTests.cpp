// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationSpatialTestClient.h"
#include "Tests/CustomNavigationSpatialTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Queries that need an unloaded tile say so, apart from searches that miss loaded tiles
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencyCoverageTest, "CustomNavigation.Residency.Coverage", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencyCoverageTest::RunTest(const FString& Parameters)
{
	constexpr double HighAbove = 1000.0;
	constexpr double OffGrid = 1000.0;
	constexpr float MaxCost = 500.f;
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FIntPoint& East = FCustomNavResidencyTestScene::East;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("Coverage"));
	const FVector WestCenter = FCustomNavResidencyTestScene::GetTileCenter(Origin, West);
	const FVector MiddleCenter = FCustomNavResidencyTestScene::GetTileCenter(Origin, Middle);
	const FVector EastCenter = FCustomNavResidencyTestScene::GetTileCenter(Origin, East);
	const FVector AboveWest = WestCenter + FVector(0.0, 0.0, HighAbove);
	const FVector BesideGrid = Origin - FVector(OffGrid, OffGrid, 0.0);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	static_cast<void>(
		Env.BuildRegion(FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyTestScene::RowSize)));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Load both ends"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West, Middle, East}, {West, East}),
		ECustomNavBuildStatus::Success);

	const FCustomNavPathSubmission Across = FCustomNavResidencyTestScene::MakePath(Key, WestCenter, EastCenter);
	TestEqual(TEXT("A missing crossing makes the route partial"), Env.FindPath(TEXT("Across"), Across).Status,
		ECustomNavPathStatus::Partial);
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Into the unloaded tile"),
		Env.FindPath(TEXT("Into"), FCustomNavResidencyTestScene::MakePath(Key, WestCenter, MiddleCenter)),
		ECustomNavPathStatus::GoalUnloaded);
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Out of the unloaded tile"),
		Env.FindPath(TEXT("Out of"), FCustomNavResidencyTestScene::MakePath(Key, MiddleCenter, WestCenter)),
		ECustomNavPathStatus::StartUnloaded);
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Above a loaded tile"),
		Env.FindPath(TEXT("Above"), FCustomNavResidencyTestScene::MakePath(Key, WestCenter, AboveWest)),
		ECustomNavPathStatus::GoalOffMesh);

	const FCustomNavSpatialTestClient Client(*this, Runtime);
	TestEqual(TEXT("Projection onto the unloaded tile"),
		Client.Project(TEXT("Unloaded"), FCustomNavSpatialTestScene::MakeProjection(Key, MiddleCenter)).Status,
		ECustomNavQueryStatus::Unloaded);
	TestEqual(TEXT("Projection above a loaded tile"),
		Client.Project(TEXT("Above"), FCustomNavSpatialTestScene::MakeProjection(Key, AboveWest)).Status,
		ECustomNavQueryStatus::NoSurface);
	TestEqual(TEXT("Projection beside the grid"),
		Client.Project(TEXT("Beside"), FCustomNavSpatialTestScene::MakeProjection(Key, BesideGrid)).Status,
		ECustomNavQueryStatus::NoSurface);
	TestEqual(TEXT("Raycast from the unloaded tile"),
		Client.Raycast(TEXT("Raycast"), FCustomNavSpatialTestScene::MakeRaycast(Key, MiddleCenter, WestCenter)).Status,
		ECustomNavQueryStatus::Unloaded);
	TestEqual(TEXT("Reachability from the unloaded tile"),
		Client.FindReachable(TEXT("Reach"), FCustomNavSpatialTestScene::MakeReachability(Key, MiddleCenter, MaxCost))
			.Status,
		ECustomNavQueryStatus::Unloaded);
	const FCustomNavRaycastResult ToSeam =
		Client.Raycast(TEXT("To the seam"), FCustomNavSpatialTestScene::MakeRaycast(Key, WestCenter, EastCenter));
	TestTrue(TEXT("A raycast stops where the loaded tiles end"),
		ToSeam.Status == ECustomNavQueryStatus::Success && ToSeam.bIsBlocked
			&& ToSeam.Location.X
				   <= FCustomNavResidencyTestScene::GetSeamX(Origin, West) + FCustomNavTileTestEnv::CoreTolerance);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A region waiting for its build answers MeshUnavailable while other regions answer, and a loaded empty tile is no
// unloaded one
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencyPendingTest, "CustomNavigation.Residency.Pending", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencyPendingTest::RunTest(const FString& Parameters)
{
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FIntPoint& East = FCustomNavResidencyTestScene::East;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("Pending"));
	const FCustomNavRegionKey Other(TEXT("Other"));
	const FVector WestCenter = FCustomNavResidencyTestScene::GetTileCenter(Origin, West);
	const FVector MiddleCenter = FCustomNavResidencyTestScene::GetTileCenter(Origin, Middle);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	for (const FCustomNavRegionKey& Region : {Key, Other})
	{
		static_cast<void>(Env.BuildRegion(
			FCustomNavResidencyTestScene::MakeRegion(Region, Origin, FCustomNavResidencyTestScene::RowSize)));
		FCustomNavResidencyTestScene::Apply(Env, TEXT("Load both ends"),
			FCustomNavResidencyTestScene::MakeLoad(Region, Origin, {West, Middle, East}, {West, East}),
			ECustomNavBuildStatus::Success);
	}

	Env.GetGate().HoldBake(Key, Middle);
	FCustomNavTileResidencyRequest LoadEmpty = FCustomNavResidencyTestScene::MakeRequest(Key);
	LoadEmpty.SetGeometry.Add(FCustomNavResidencyTestScene::MakeEmpty(Middle));
	LoadEmpty.LoadTiles.Add(Middle);
	const FCustomNavRequestHandle Handle =
		Env.TestAccepted(TEXT("Load an empty middle"), Runtime.SubmitTileResidency(LoadEmpty));
	TestTrue(TEXT("The build is paused"), Env.GetGate().WaitForHeldBake());
	const FCustomNavPathSubmission Into = FCustomNavResidencyTestScene::MakePath(Key, WestCenter, MiddleCenter);
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("While the region builds"),
		Env.FindPath(TEXT("While the region builds"), Into), ECustomNavPathStatus::MeshUnavailable);
	TestEqual(TEXT("Another region answers meanwhile"),
		Env.FindPath(TEXT("Other region"), FCustomNavResidencyTestScene::MakePath(Other, WestCenter, MiddleCenter))
			.Status,
		ECustomNavPathStatus::GoalUnloaded);
	Env.GetGate().ReleaseBakes();
	Env.TestBuild(TEXT("Load an empty middle"), Env.WaitForBuild(TEXT("Load an empty middle"), Handle),
		ECustomNavBuildStatus::Success, true);

	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("With the empty middle"), Mesh, {West, Middle, East});
	const FCustomNavTileInfo* const MiddleTile = Mesh.IsValid() ? Mesh->FindTile(Middle) : nullptr;
	TestTrue(TEXT("The middle tile is resident and empty"), MiddleTile != nullptr && MiddleTile->NumPolygons == 0);
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Into the loaded empty tile"),
		Env.FindPath(TEXT("Into the loaded empty tile"), Into), ECustomNavPathStatus::GoalOffMesh);
	const FCustomNavSpatialTestClient Client(*this, Runtime);
	TestEqual(TEXT("Projection onto the loaded empty tile"),
		Client.Project(TEXT("Empty"), FCustomNavSpatialTestScene::MakeProjection(Key, MiddleCenter)).Status,
		ECustomNavQueryStatus::NoSurface);
	return true;
}

#endif
