// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationSpatialInputChecks.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Tests/CustomNavigationSpatialTestClient.h"
#include "Tests/CustomNavigationSpatialTestQueries.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Malformed requests are refused at once, and a region in another frame has no mesh for a query
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavSpatialInputTest, "CustomNavigation.Runtime.SpatialQueries.InvalidInput", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavSpatialInputTest::RunTest(const FString& Parameters)
{
	constexpr uint64 OtherFrame = 1;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("SpatialInput"));
	const FCustomNavSpatialTestQueries Queries(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)).IsValid())
	{
		return false;
	}
	const FCustomNavSpatialInputChecks Checks(Env, Queries);
	Checks.TestProjections();
	Checks.TestRaycasts();
	Checks.TestReachability();
	Checks.TestAreaCosts();

	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavSpatialTestClient Client(*this, Runtime);
	FCustomNavProjectionSubmission Projection;
	Projection.Request = Queries.Projection;
	Projection.CoordinateFrame = OtherFrame;
	Client.TestUnavailable(TEXT("Projection in another frame"),
		Client.WaitForProjection(TEXT("Projection in another frame"), Runtime.SubmitProjection(Projection).Handle));
	FCustomNavRaycastSubmission Raycast;
	Raycast.Request = Queries.Raycast;
	Raycast.CoordinateFrame = OtherFrame;
	Client.TestUnavailable(TEXT("Raycast in another frame"),
		Client.WaitForRaycast(TEXT("Raycast in another frame"), Runtime.SubmitRaycast(Raycast).Handle));
	FCustomNavReachabilitySubmission Search;
	Search.Request = Queries.Reachability;
	Search.CoordinateFrame = OtherFrame;
	Client.TestUnavailable(TEXT("Search in another frame"),
		Client.WaitForReachability(TEXT("Search in another frame"), Runtime.SubmitReachability(Search).Handle));
	Env.TestNothingHeld(TEXT("After everything was collected"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A finite point too far from the region's origin for Detour's floats is refused by the worker, without a revision
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavSpatialOutOfRangeTest, "CustomNavigation.Runtime.SpatialQueries.OutOfRange",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavSpatialOutOfRangeTest::RunTest(const FString& Parameters)
{
	// Finite as a double, so submission accepts it; only the worker knows the origin it is measured from.
	constexpr double BeyondFloats = 1.0e39;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("SpatialOutOfRange"));
	const FCustomNavSpatialTestQueries Queries(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)).IsValid())
	{
		return false;
	}
	const FCustomNavSpatialTestClient Client(*this, Env.GetRuntime());
	FCustomNavProjectionRequest Projection = Queries.Projection;
	Projection.Point.X = BeyondFloats;
	const FCustomNavProjectionResult Projected = Client.Project(TEXT("Projection"), Projection);
	Client.TestRefusedByWorker(TEXT("Projection"), Projected.Status, Projected.Revision);
	FCustomNavRaycastRequest Raycast = Queries.Raycast;
	Raycast.End.Y = BeyondFloats;
	const FCustomNavRaycastResult Traced = Client.Raycast(TEXT("Raycast"), Raycast);
	Client.TestRefusedByWorker(TEXT("Raycast"), Traced.Status, Traced.Revision);
	FCustomNavReachabilityRequest Search = Queries.Reachability;
	Search.Start.Location.Z = -BeyondFloats;
	const FCustomNavReachabilityResult Reached = Client.FindReachable(TEXT("Search"), Search);
	Client.TestRefusedByWorker(TEXT("Search"), Reached.Status, Reached.Revision);
	Env.TestNothingHeld(TEXT("After everything was collected"));
	return true;
}

#endif
