// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestProcess.h"
#include "Tests/CustomNavigationRuntimeTileClient.h"
#include "HAL/RunnableThread.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Tiles streamed from another thread keep their dropped input while loaded, while the game thread is blocked
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeTileOwnershipTest, "CustomNavigation.Runtime.TileOwnership", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileOwnershipTest::RunTest(const FString& Parameters)
{
	if (!FCustomNavRuntimeTestProcess::IsChild(*this))
	{
		return FCustomNavRuntimeTestProcess::Start(*this);
	}

	FCustomNavRuntimeTileClient Client(*this);
	const TUniquePtr<FRunnableThread> Thread(FRunnableThread::Create(&Client, TEXT("CustomNavRuntimeTileClient")));
	if (!TestTrue(TEXT("Client thread started"), Thread.IsValid()))
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}
	// Stall the child game thread to prove the runtime can finish without it.
	Thread->WaitForCompletion();

	const FCustomNavRuntimeTileClientReport& Report = Client.GetReport();
	TestTrue(TEXT("Client finished"), Report.bIsFinished != 0);
	TestFalse(TEXT("No work ran on the game thread"), Report.bHasUsedGameThread != 0);
	TestEqual(TEXT("Every tile was submitted"), Report.NumSubmitted, FCustomNavTileTestEnv::NumTiles);
	TestEqual(TEXT("Every load has its result"), Report.Loads.Num(), Report.NumSubmitted);
	for (const FCustomNavTileCompletion& Load : Report.Loads)
	{
		TestEqual(TEXT("Load succeeded"), Load.Status, ECustomNavBuildStatus::Success);
		TestTrue(TEXT("Load was published"), Load.Revision > 0);
	}
	TestEqual(TEXT("Every tile was baked once"), Report.NumBakes, FCustomNavTileTestEnv::NumTiles);
	TestTrue(TEXT("The dropped input lives while its tile is loaded"), Report.bWasInputAlive != 0);
	FCustomNavPathTestChecks::TestCompleteRoute(
		*this, TEXT("Route over the loaded tiles"), Report.Path, Report.PathRequest);

	TestEqual(TEXT("Every unload has its result"), Report.Unloads.Num(), Report.Loads.Num());
	for (const FCustomNavTileCompletion& Unload : Report.Unloads)
	{
		// Unloads that join the publication of the last one end with the empty region's status.
		const bool bIsPublished =
			Unload.Status == ECustomNavBuildStatus::Success || Unload.Status == ECustomNavBuildStatus::NoGeometry;
		TestTrue(TEXT("Unload was published"), bIsPublished && Unload.Revision > 0);
	}
	TestTrue(TEXT("The input is freed once its tile is unloaded"), Report.bWasInputReleased != 0);
	return FCustomNavRuntimeTestProcess::FinishChild(*this, true);
}

#endif
