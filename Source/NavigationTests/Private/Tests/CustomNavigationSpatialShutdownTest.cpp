// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeShutdownCall.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestProcess.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Tests/CustomNavigationSpatialTestClient.h"
#include "Tests/CustomNavigationSpatialTestQueries.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Shutdown ends running and queued spatial queries as Cancelled at once and refuses new ones
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavSpatialShutdownTest, "CustomNavigation.Runtime.SpatialQueries.Shutdown", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavSpatialShutdownTest::RunTest(const FString& Parameters)
{
	if (!FCustomNavRuntimeTestProcess::IsChild(*this))
	{
		return FCustomNavRuntimeTestProcess::Start(*this);
	}
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("SpatialShutdown"));
	const FCustomNavSpatialTestQueries Queries(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.InitSerial() || !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)).IsValid())
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavSpatialTestClient Client(*this, Runtime);
	Env.GetGate().HoldQueries();
	const FCustomNavRequestHandle Search = Client.SubmitReachability(TEXT("Search"), Queries.Reachability);
	const FCustomNavRequestHandle Raycast = Client.SubmitRaycast(TEXT("Raycast"), Queries.Raycast);
	const FCustomNavRequestHandle Projection = Client.SubmitProjection(TEXT("Projection"), Queries.Projection);
	TestTrue(TEXT("The search is held"), Env.GetGate().WaitForHeldQuery());

	FCustomNavRuntimeShutdownCall Call(Runtime);
	TestTrue(TEXT("The shutdown started"), Call.Start());
	Client.TestCancelled(TEXT("Search"), Client.WaitForReachability(TEXT("Search"), Search));
	Client.TestCancelled(TEXT("Raycast"), Client.WaitForRaycast(TEXT("Raycast"), Raycast));
	Client.TestCancelled(TEXT("Projection"), Client.WaitForProjection(TEXT("Projection"), Projection));
	TestFalse(TEXT("The results did not wait for the held query"), Call.HasReturned());
	Env.GetGate().ReleaseAll();
	Call.Join();

	FCustomNavProjectionSubmission LateProjection;
	LateProjection.Request = Queries.Projection;
	Env.TestRefused(TEXT("Projection after the shutdown"), Runtime.SubmitProjection(LateProjection),
		ECustomNavSubmitStatus::ShutDown);
	FCustomNavRaycastSubmission LateRaycast;
	LateRaycast.Request = Queries.Raycast;
	Env.TestRefused(
		TEXT("Raycast after the shutdown"), Runtime.SubmitRaycast(LateRaycast), ECustomNavSubmitStatus::ShutDown);
	FCustomNavReachabilitySubmission LateSearch;
	LateSearch.Request = Queries.Reachability;
	Env.TestRefused(
		TEXT("Search after the shutdown"), Runtime.SubmitReachability(LateSearch), ECustomNavSubmitStatus::ShutDown);
	Env.TestNothingHeld(TEXT("After the shutdown"));
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return FCustomNavRuntimeTestProcess::FinishChild(*this, true);
}

#endif
