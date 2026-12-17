// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Tests/CustomNavigationSpatialTestClient.h"
#include "Tests/CustomNavigationSpatialTestQueries.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A rebuild or a removal before collection turns finished and running results into MeshUnavailable
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavSpatialStaleResultsTest,
	"CustomNavigation.Runtime.SpatialQueries.StaleResults", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavSpatialStaleResultsTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("SpatialStale"));
	const FCustomNavSpatialTestQueries Queries(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	if (!Env.InitSerial() || !Env.BuildRegion(Region).IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavSpatialTestClient Client(*this, Runtime);
	const FCustomNavRequestHandle Projection = Client.SubmitProjection(TEXT("Finished projection"), Queries.Projection);
	const FCustomNavRequestHandle Raycast = Client.SubmitRaycast(TEXT("Finished raycast"), Queries.Raycast);
	const FCustomNavRequestHandle Search = Client.SubmitReachability(TEXT("Finished search"), Queries.Reachability);
	TestTrue(TEXT("All finished"), Client.WaitUntilFinished(TEXT("Finished projection"), Projection)
									   && Client.WaitUntilFinished(TEXT("Finished raycast"), Raycast)
									   && Client.WaitUntilFinished(TEXT("Finished search"), Search));
	const FBox FarBox =
		FCustomNavRuntimeTestScene::MakeObstacleBounds(FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 1)));
	Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(FarBox));
	Env.TestBuild(TEXT("Rebuild of a far tile"),
		Env.WaitForBuild(TEXT("Rebuild of a far tile"),
			Env.TestAccepted(TEXT("Rebuild of a far tile"),
				Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, FarBox)))),
		ECustomNavBuildStatus::Success, true);
	Client.TestUnavailable(
		TEXT("Finished projection"), Client.WaitForProjection(TEXT("Finished projection"), Projection));
	Client.TestUnavailable(TEXT("Finished raycast"), Client.WaitForRaycast(TEXT("Finished raycast"), Raycast));
	Client.TestUnavailable(TEXT("Finished search"), Client.WaitForReachability(TEXT("Finished search"), Search));

	// The worker takes the mesh before the gate holds it, so the held search runs on the revision replaced below.
	Env.GetGate().HoldQueries();
	const FCustomNavRequestHandle Running = Client.SubmitReachability(TEXT("Running search"), Queries.Reachability);
	TestTrue(TEXT("The search is held"), Env.GetGate().WaitForHeldQuery());
	const FBox OtherBox =
		FCustomNavRuntimeTestScene::MakeObstacleBounds(FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 1)));
	Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(OtherBox));
	Env.TestBuild(TEXT("Rebuild during the search"),
		Env.WaitForBuild(TEXT("Rebuild during the search"),
			Env.TestAccepted(TEXT("Rebuild during the search"),
				Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, OtherBox)))),
		ECustomNavBuildStatus::Success, true);
	Env.GetGate().ReleaseQueries();
	Client.TestUnavailable(TEXT("Running search"), Client.WaitForReachability(TEXT("Running search"), Running));
	const FCustomNavRegionMeshPtr Current = Runtime.GetCurrentMesh(Key);
	const FCustomNavProjectionResult Fresh = Client.Project(TEXT("Fresh projection"), Queries.Projection);
	TestTrue(TEXT("Fresh projection: on the current revision"),
		Current.IsValid() && Fresh.Status == ECustomNavQueryStatus::Success && Fresh.Revision == Current->Revision);

	const FCustomNavRequestHandle Removed = Client.SubmitRaycast(TEXT("Before the removal"), Queries.Raycast);
	TestTrue(TEXT("Finished before the removal"), Client.WaitUntilFinished(TEXT("Before the removal"), Removed));
	TestTrue(TEXT("Region removed"), Runtime.RemoveRegion(Key));
	Client.TestUnavailable(TEXT("Before the removal"), Client.WaitForRaycast(TEXT("Before the removal"), Removed));
	Client.TestUnavailable(TEXT("After the removal"), Client.Project(TEXT("After the removal"), Queries.Projection));
	Env.TestNothingHeld(TEXT("After everything was collected"));
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// All query kinds share the request limit and the result memory with paths
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavSpatialSharedLimitsTest,
	"CustomNavigation.Runtime.SpatialQueries.SharedLimits", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavSpatialSharedLimitsTest::RunTest(const FString& Parameters)
{
	constexpr int32 MaxRequests = 3;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("SpatialLimits"));
	const FCustomNavSpatialTestQueries Queries(Key, Center);
	FCustomNavRuntimeConfig Config;
	Config.NumQueryWorkers = 1;
	Config.MaxPathRequests = MaxRequests;
	Config.MaxPathResultBytes =
		FCustomNavRuntimeConfig::EstimateReachabilityResultBytes(Queries.Reachability.Limits.MaxPolygons);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config) || !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)).IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavSpatialTestClient Client(*this, Runtime);
	FCustomNavReachabilitySubmission Huge;
	Huge.Request = Queries.Reachability;
	Huge.Request.Limits.MaxPolygons = FCustomNavReachabilityLimits::MaxPolygonsLimit;
	Env.TestRefused(TEXT("A search whose output could never fit"), Runtime.SubmitReachability(Huge),
		ECustomNavSubmitStatus::InvalidInput);

	Env.GetGate().HoldQueries();
	const FCustomNavRequestHandle Running = Client.SubmitProjection(TEXT("Running projection"), Queries.Projection);
	TestTrue(TEXT("The projection is held"), Env.GetGate().WaitForHeldQuery());
	const FCustomNavRequestHandle Search = Client.SubmitReachability(TEXT("Search"), Queries.Reachability);
	const FCustomNavRequestHandle Raycast = Client.SubmitRaycast(TEXT("Raycast"), Queries.Raycast);
	FCustomNavProjectionSubmission Projection;
	Projection.Request = Queries.Projection;
	Env.TestRefused(TEXT("A projection over the request limit"), Runtime.SubmitProjection(Projection),
		ECustomNavSubmitStatus::QueueFull);
	Env.TestRefused(TEXT("A path over the request limit"),
		Runtime.SubmitPath(FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center)),
		ECustomNavSubmitStatus::QueueFull);

	TestTrue(TEXT("The raycast is cancelled"), Runtime.Cancel(Raycast));
	Client.TestCancelled(TEXT("Raycast"), Client.WaitForRaycast(TEXT("Raycast"), Raycast));
	FCustomNavReachabilitySubmission Second;
	Second.Request = Queries.Reachability;
	Env.TestRefused(TEXT("A second search over the memory limit"), Runtime.SubmitReachability(Second),
		ECustomNavSubmitStatus::QueueFull);
	const FCustomNavRequestHandle Later =
		Client.SubmitProjection(TEXT("Projection in the freed place"), Queries.Projection);

	Env.GetGate().ReleaseQueries();
	TestEqual(TEXT("Running projection"), Client.WaitForProjection(TEXT("Running projection"), Running).Status,
		ECustomNavQueryStatus::Success);
	TestEqual(
		TEXT("Search"), Client.WaitForReachability(TEXT("Search"), Search).Status, ECustomNavQueryStatus::Success);
	TestEqual(TEXT("Projection in the freed place"),
		Client.WaitForProjection(TEXT("Projection in the freed place"), Later).Status, ECustomNavQueryStatus::Success);
	Env.TestNothingHeld(TEXT("After everything was collected"));
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Queued and running spatial queries can be cancelled, and each collector takes only its own kind
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavSpatialCancelTest, "CustomNavigation.Runtime.SpatialQueries.Cancel", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavSpatialCancelTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("SpatialCancel"));
	const FCustomNavSpatialTestQueries Queries(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.InitSerial() || !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)).IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavSpatialTestClient Client(*this, Runtime);
	Env.GetGate().HoldQueries();
	const FCustomNavRequestHandle Running = Client.SubmitReachability(TEXT("Running search"), Queries.Reachability);
	const FCustomNavRequestHandle Projection = Client.SubmitProjection(TEXT("Queued projection"), Queries.Projection);
	const FCustomNavRequestHandle Raycast = Client.SubmitRaycast(TEXT("Queued raycast"), Queries.Raycast);
	const FCustomNavRequestHandle Kept = Client.SubmitProjection(TEXT("Kept projection"), Queries.Projection);
	TestTrue(TEXT("The search is held"), Env.GetGate().WaitForHeldQuery());

	TestTrue(TEXT("The queued projection is cancelled"), Runtime.Cancel(Projection));
	TestTrue(TEXT("The queued raycast is cancelled"), Runtime.Cancel(Raycast));
	TestTrue(TEXT("The running search is cancelled"), Runtime.Cancel(Running));
	TestFalse(TEXT("A query is cancelled once"), Runtime.Cancel(Running));
	// The worker is still held, so the results do not come from it.
	Client.TestCancelled(TEXT("Queued projection"), Client.WaitForProjection(TEXT("Queued projection"), Projection));
	Client.TestCancelled(TEXT("Queued raycast"), Client.WaitForRaycast(TEXT("Queued raycast"), Raycast));
	Client.TestCancelled(TEXT("Running search"), Client.WaitForReachability(TEXT("Running search"), Running));

	Env.GetGate().ReleaseQueries();
	TestTrue(TEXT("The kept projection finishes"), Client.WaitUntilFinished(TEXT("Kept projection"), Kept));
	Client.TestProjectionIgnored(TEXT("Kept projection"), Kept);
	TestEqual(TEXT("Kept projection"), Client.WaitForProjection(TEXT("Kept projection"), Kept).Status,
		ECustomNavQueryStatus::Success);
	Env.TestNothingHeld(TEXT("After everything was collected"));
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

#endif
