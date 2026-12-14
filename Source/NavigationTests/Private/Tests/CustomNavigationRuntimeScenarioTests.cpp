// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationRuntimeScenario.h"
#include "Tests/CustomNavigationRuntimeTestProcess.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "HAL/RunnableThread.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Build, local rebuild and a cross-tile route while the game thread is blocked and no world is involved
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeScenarioTest, "CustomNavigation.Runtime.WithoutGameThread", FCustomNavTileTestEnv::Flags)

bool FCustomNavRuntimeScenarioTest::RunTest(const FString& Parameters)
{
	if (!FCustomNavRuntimeTestProcess::IsChild(*this))
	{
		return FCustomNavRuntimeTestProcess::Start(*this);
	}

	FCustomNavRuntimeScenario Scenario(*this);
	const TUniquePtr<FRunnableThread> Thread(FRunnableThread::Create(&Scenario, TEXT("CustomNavRuntimeScenario")));
	if (!TestTrue(TEXT("Scenario thread started"), Thread.IsValid()))
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}
	// Stall the child game thread to prove the runtime can finish without it.
	Thread->WaitForCompletion();

	const FCustomNavRuntimeScenarioReport& Report = Scenario.GetReport();
	const FBox RouteCheck = FCustomNavTileTestEnv::MakeRouteCheck(Report.Obstacle);
	TestTrue(TEXT("Scenario finished"), Report.bIsFinished != 0);
	TestFalse(TEXT("No work ran on the game thread"), Report.bHasUsedGameThread != 0);
	TestEqual(TEXT("Build succeeded"), Report.Build.Status, ECustomNavBuildStatus::Success);
	TestEqual(TEXT("Every tile was baked once"), Report.NumTilesBuilt, FCustomNavTileTestEnv::NumTiles);
	FCustomNavPathTestChecks::TestCompleteRoute(
		*this, TEXT("Before the update"), Report.PathBeforeUpdate, Report.PathRequest);
	TestEqual(
		TEXT("The first route is on the first revision"), Report.PathBeforeUpdate.Revision, Report.Build.Revision);
	TestTrue(TEXT("The first route crosses the later obstacle"),
		FCustomNavPathTestChecks::DoesRouteCross(Report.PathBeforeUpdate.Waypoints, RouteCheck));

	TestEqual(TEXT("Update succeeded"), Report.Update.Status, ECustomNavBuildStatus::Success);
	TestTrue(TEXT("The update has a newer revision"), Report.Update.Revision > Report.Build.Revision);
	TestEqual(TEXT("Only the changed tile was baked again"), Report.NumTilesRebuilt, 1);
	FCustomNavPathTestChecks::TestCompleteRoute(
		*this, TEXT("After the update"), Report.PathAfterUpdate, Report.PathRequest);
	TestEqual(TEXT("The second route is on the new revision"), Report.PathAfterUpdate.Revision, Report.Update.Revision);
	TestFalse(TEXT("The second route avoids the obstacle"),
		FCustomNavPathTestChecks::DoesRouteCross(Report.PathAfterUpdate.Waypoints, RouteCheck));
	return FCustomNavRuntimeTestProcess::FinishChild(*this, true);
}

#endif
