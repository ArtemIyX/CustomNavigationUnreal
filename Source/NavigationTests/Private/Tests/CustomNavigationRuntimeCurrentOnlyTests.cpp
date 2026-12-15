// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A held rebuild makes its own region unavailable and leaves the others alone
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeHeldRebuildTest, "CustomNavigation.Runtime.HeldRebuild", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeHeldRebuildTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FVector OtherCenter(6000.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("Rebuilding"));
	const FCustomNavRegionKey OtherKey(TEXT("Unaffected"));
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	const FCustomNavPathSubmission OtherPath = FCustomNavRuntimeTestScene::MakeCrossTilePath(OtherKey, OtherCenter);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	const FCustomNavRegionMeshPtr First = Env.BuildRegion(Region);
	const FCustomNavRegionMeshPtr Other =
		Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(OtherKey, OtherCenter));
	if (!First.IsValid() || !Other.IsValid())
	{
		return false;
	}

	// Queries run in the order of their submission, so the old route is finished once the later one is.
	const FCustomNavRequestHandle OldRoute = Env.TestAccepted(TEXT("Old route"), Runtime.SubmitPath(Path));
	FCustomNavPathTestChecks::TestCompleteRoute(
		*this, TEXT("Before the rebuild"), Env.FindPath(TEXT("Before the rebuild"), OtherPath), OtherPath.Request);

	const FBox Obstacle = FCustomNavRuntimeTestScene::MakeRouteObstacle(Center);
	Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(Obstacle));
	Env.GetGate().HoldBake(Key, FIntPoint(0, 0));
	const FCustomNavRequestHandle Update = Env.TestAccepted(
		TEXT("Update"), Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, Obstacle)));
	TestTrue(TEXT("The rebuild is held"), Env.GetGate().WaitForHeldBake());

	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Old result collected after the change"),
		Env.WaitForPath(TEXT("Old route"), OldRoute), ECustomNavPathStatus::MeshUnavailable);
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Pending revision"), Env.FindPath(TEXT("Pending revision"), Path),
		ECustomNavPathStatus::MeshUnavailable);
	TestFalse(TEXT("The rebuilding region has no mesh"), Runtime.GetCurrentMesh(Key).IsValid());
	const FCustomNavPathResult OtherRoute = Env.FindPath(TEXT("Unaffected region"), OtherPath);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Unaffected region"), OtherRoute, OtherPath.Request);
	TestEqual(TEXT("Unaffected region: same revision"), OtherRoute.Revision, Other->Revision);
	TestTrue(TEXT("Unaffected region: same mesh"), Runtime.GetCurrentMesh(OtherKey) == Other);

	Env.GetGate().ReleaseBakes();
	const FCustomNavBuildCompletion Completion = Env.WaitForBuild(TEXT("Update"), Update);
	Env.TestBuild(TEXT("Update"), Completion, ECustomNavBuildStatus::Success, true);
	const FCustomNavPathResult NewRoute = Env.FindPath(TEXT("New revision"), Path);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("New revision"), NewRoute, Path.Request);
	TestEqual(TEXT("New revision: reported by the route"), NewRoute.Revision, Completion.Revision);
	TestFalse(TEXT("New revision: avoids the obstacle"),
		FCustomNavPathTestChecks::DoesRouteCross(NewRoute.Waypoints, FCustomNavTileTestEnv::MakeRouteCheck(Obstacle)));
	Env.TestNothingHeld(TEXT("After everything was collected"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A search that already took its mesh still loses its result when the region changes before it ends
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeRunningQueryTest, "CustomNavigation.Runtime.RunningQuery", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeRunningQueryTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("RunningQuery"));
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.InitSerial())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	if (!Env.BuildRegion(Region).IsValid())
	{
		return false;
	}

	Env.GetGate().HoldQueries();
	const FCustomNavRequestHandle Running = Env.TestAccepted(TEXT("Running query"), Runtime.SubmitPath(Path));
	const FCustomNavRequestHandle Queued = Env.TestAccepted(TEXT("Queued query"), Runtime.SubmitPath(Path));
	TestTrue(TEXT("The first query is held"), Env.GetGate().WaitForHeldQuery());
	const FCustomNavRegionMeshPtr Second = Env.BuildRegion(Region);
	Env.GetGate().ReleaseQueries();

	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Query on the replaced mesh"),
		Env.WaitForPath(TEXT("Running query"), Running), ECustomNavPathStatus::MeshUnavailable);
	// The queue holds requests, not meshes: a query that starts after the publication uses the new revision.
	const FCustomNavPathResult Route = Env.WaitForPath(TEXT("Queued query"), Queued);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Queued query"), Route, Path.Request);
	TestTrue(TEXT("Queued query: on the new revision"), Second.IsValid() && Route.Revision == Second->Revision);
	return true;
}

#endif
