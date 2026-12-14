// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "HAL/UnrealMemory.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Queued and running queries can be cancelled, and their results are there before the worker moves on
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeCancelPathTest, "CustomNavigation.Runtime.CancelPath", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeCancelPathTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("CancelPath"));
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)).IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Env.GetGate().HoldQueries();
	const FCustomNavRequestHandle Running = Env.TestAccepted(TEXT("Running"), Runtime.SubmitPath(Path));
	const FCustomNavRequestHandle Queued = Env.TestAccepted(TEXT("Queued"), Runtime.SubmitPath(Path));
	const FCustomNavRequestHandle Kept = Env.TestAccepted(TEXT("Kept"), Runtime.SubmitPath(Path));
	TestTrue(TEXT("The first query is held"), Env.GetGate().WaitForHeldQuery());

	TestTrue(TEXT("The queued query is cancelled"), Runtime.Cancel(Queued));
	TestTrue(TEXT("The running query is cancelled"), Runtime.Cancel(Running));
	TestFalse(TEXT("A query is cancelled once"), Runtime.Cancel(Running));
	TestFalse(TEXT("An unset handle names nothing"), Runtime.Cancel(FCustomNavRequestHandle()));
	// The worker is still held, so the results do not come from it.
	Env.TestCancelled(TEXT("Queued"), Env.WaitForPath(TEXT("Queued"), Queued));
	Env.TestCancelled(TEXT("Running"), Env.WaitForPath(TEXT("Running"), Running));

	Env.GetGate().ReleaseQueries();
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Kept"), Env.WaitForPath(TEXT("Kept"), Kept), Path.Request);
	Env.TestNothingHeld(TEXT("After everything was collected"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A collected cancellation leaves the running search's reservation in place until the worker drains it.
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeCancelledPathBudgetTest,
	"CustomNavigation.Runtime.CancelledPathBudget", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeCancelledPathBudgetTest::RunTest(const FString& Parameters)
{
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("CancelledPathBudget"));
	const FCustomNavPathSubmission Small = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	FCustomNavPathSubmission Large = Small;
	Large.Request.Limits.MaxWaypoints = FCustomNavPathLimits::MaxBufferEntries;
	const int64 LargeBytes = static_cast<int64>(FMemory::QuantizeSize(
		static_cast<SIZE_T>(Large.Request.Limits.MaxWaypoints) * sizeof(FVector), alignof(FVector)));
	const int64 SmallBytes = static_cast<int64>(FMemory::QuantizeSize(
		static_cast<SIZE_T>(Small.Request.Limits.MaxWaypoints) * sizeof(FVector), alignof(FVector)));
	FCustomNavRuntimeConfig Config;
	Config.MaxPathResultBytes = LargeBytes + SmallBytes;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config) || !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)).IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Env.GetGate().HoldQueries();
	const FCustomNavRequestHandle Running = Env.TestAccepted(TEXT("Running search"), Runtime.SubmitPath(Large));
	if (!Running.IsValid() || !TestTrue(TEXT("The running search is held"), Env.GetGate().WaitForHeldQuery()))
	{
		return false;
	}
	const FCustomNavRequestHandle DrainMarker = Env.TestAccepted(TEXT("Drain marker"), Runtime.SubmitPath(Small));
	TestTrue(TEXT("Cancel the running search"), Runtime.Cancel(Running));
	Env.TestCancelled(TEXT("Collected while held"), Env.WaitForPath(TEXT("Collected while held"), Running));
	TestEqual(TEXT("The cancelled search still holds its reservation"), Runtime.GetStats().PathResultBytes,
		Config.MaxPathResultBytes);
	Env.TestRefused(TEXT("A second large search cannot fit until the worker drains"),
		Runtime.SubmitPath(Large), ECustomNavSubmitStatus::QueueFull);

	Env.GetGate().ReleaseQueries();
	FCustomNavPathTestChecks::TestCompleteRoute(
		*this, TEXT("Drain marker"), Env.WaitForPath(TEXT("Drain marker"), DrainMarker), Small.Request);
	TestEqual(TEXT("The drained reservation and collected marker released all bytes"), Runtime.GetStats().PathResultBytes,
		int64{0});
	const FCustomNavRequestHandle Retried = Env.TestAccepted(TEXT("Retry after draining"), Runtime.SubmitPath(Large));
	FCustomNavPathTestChecks::TestCompleteRoute(
		*this, TEXT("Retry after draining"), Env.WaitForPath(TEXT("Retry after draining"), Retried), Large.Request);
	Env.TestNothingHeld(TEXT("After the retry"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A cancelled build publishes nothing, and the next update still bakes the tiles it owed
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeCancelBuildTest, "CustomNavigation.Runtime.CancelBuild", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeCancelBuildTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("CancelBuild"));
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	if (!Env.Init() || !Env.BuildRegion(Region).IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FBox FirstBox = FCustomNavRuntimeTestScene::MakeRouteObstacle(Center);
	Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(FirstBox));
	Env.GetGate().HoldBake(Key, FIntPoint(0, 0));
	const FCustomNavRequestHandle Cancelled = Env.TestAccepted(TEXT("Cancelled update"),
		Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, FirstBox)));
	TestTrue(TEXT("The bake is held"), Env.GetGate().WaitForHeldBake());
	TestTrue(TEXT("The build is cancelled"), Runtime.Cancel(Cancelled));
	TestFalse(TEXT("A build is cancelled once"), Runtime.Cancel(Cancelled));
	const FCustomNavBuildCompletion Completion = Env.WaitForBuild(TEXT("Cancelled update"), Cancelled);
	// Nothing newer was submitted, so the region still waits for this revision although it was given up.
	Env.TestBuild(TEXT("Cancelled update"), Completion, ECustomNavBuildStatus::Cancelled, true);
	TestFalse(TEXT("A cancelled build publishes nothing"), Runtime.GetCurrentMesh(Key).IsValid());
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("After the cancel"), Env.FindPath(TEXT("After the cancel"), Path),
		ECustomNavPathStatus::MeshUnavailable);

	Env.GetGate().ReleaseBakes();
	const FBox LaterBox =
		FCustomNavRuntimeTestScene::MakeObstacleBounds(FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 0)));
	Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(LaterBox));
	const FCustomNavRequestHandle Later = Env.TestAccepted(TEXT("Later update"),
		Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, LaterBox)));
	Env.TestBuild(
		TEXT("Later update"), Env.WaitForBuild(TEXT("Later update"), Later), ECustomNavBuildStatus::Success, true);
	Env.TestMatchesFreshBuild(TEXT("After the later update"), Region);
	Env.TestNothingHeld(TEXT("After everything was collected"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A build cancelled before the builder reached it leaves its tiles to the next update as well
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeCancelQueuedBuildTest, "CustomNavigation.Runtime.CancelQueuedBuild",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeCancelQueuedBuildTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("CancelQueuedBuild"));
	const FCustomNavRegionKey BusyKey(TEXT("Busy"));
	FCustomNavRuntimeTestEnv Env(*this);
	FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	if (!Env.Init() || !Env.BuildRegion(Region).IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Env.GetGate().HoldBake(BusyKey, FIntPoint(0, 0));
	const FCustomNavRequestHandle Busy = Env.TestAccepted(
		TEXT("Busy"), Runtime.SubmitRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(BusyKey, Center)));
	TestTrue(TEXT("The builder is held"), Env.GetGate().WaitForHeldBake());

	const FBox FirstBox = FCustomNavRuntimeTestScene::MakeRouteObstacle(Center);
	Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(FirstBox));
	const FCustomNavRequestHandle Cancelled = Env.TestAccepted(TEXT("Cancelled update"),
		Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, FirstBox)));
	TestTrue(TEXT("The build is cancelled"), Runtime.Cancel(Cancelled));
	const FBox LaterBox =
		FCustomNavRuntimeTestScene::MakeObstacleBounds(FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 0)));
	Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(LaterBox));
	const FCustomNavRequestHandle Later = Env.TestAccepted(TEXT("Later update"),
		Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, LaterBox)));
	Env.GetGate().ReleaseBakes();

	Env.TestBuild(TEXT("Cancelled update"), Env.WaitForBuild(TEXT("Cancelled update"), Cancelled),
		ECustomNavBuildStatus::Cancelled, false);
	Env.TestBuild(TEXT("Busy"), Env.WaitForBuild(TEXT("Busy"), Busy), ECustomNavBuildStatus::Success, true);
	Env.TestBuild(
		TEXT("Later update"), Env.WaitForBuild(TEXT("Later update"), Later), ECustomNavBuildStatus::Success, true);
	Env.TestMatchesFreshBuild(TEXT("After the later update"), Region);
	Env.TestNothingHeld(TEXT("After everything was collected"));
	return true;
}

#endif
