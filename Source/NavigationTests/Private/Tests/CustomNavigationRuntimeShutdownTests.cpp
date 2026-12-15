// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeBurst.h"
#include "Tests/CustomNavigationRuntimeShutdownCall.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestProcess.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"
#include "HAL/PlatformTime.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Sleeping workers wake up and end; afterwards the runtime refuses work but still answers
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeShutdownIdleTest, "CustomNavigation.Runtime.ShutdownIdle", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeShutdownIdleTest::RunTest(const FString& Parameters)
{
	if (!FCustomNavRuntimeTestProcess::IsChild(*this))
	{
		return FCustomNavRuntimeTestProcess::Start(*this);
	}

	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("ShutdownIdle"));
	const FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	{
		FCustomNavRuntimeTestEnv Unused(*this);
		TestTrue(TEXT("A runtime can end unused"), Unused.Init());
	}
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.BuildRegion(Region).IsValid())
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavRequestHandle Finished = Env.TestAccepted(TEXT("Finished query"), Runtime.SubmitPath(Path));
	constexpr double FinishTimeoutSeconds = 30.0;
	const double Deadline = FPlatformTime::Seconds() + FinishTimeoutSeconds;
	while (!Runtime.IsPathFinishedForTesting(Finished) && FPlatformTime::Seconds() < Deadline)
	{
		FPlatformProcess::SleepNoStats(0.001f);
	}
	if (!TestTrue(TEXT("The query finished before shutdown"), Runtime.IsPathFinishedForTesting(Finished)))
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}
	Runtime.Shutdown();

	// The region ended with the runtime, so its route is not current any more.
	TestEqual(TEXT("A finished query still yields a result"), Env.WaitForPath(TEXT("Finished query"), Finished).Status,
		ECustomNavPathStatus::MeshUnavailable);
	TestFalse(TEXT("No mesh is left"), Runtime.GetCurrentMesh(Key).IsValid());
	TestFalse(TEXT("No region is left"), Runtime.RemoveRegion(Key));
	Env.TestRefused(TEXT("Region after the shutdown"), Runtime.SubmitRegion(Region), ECustomNavSubmitStatus::ShutDown);
	Env.TestRefused(TEXT("Update after the shutdown"),
		Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, Region.Region.WorldBounds)),
		ECustomNavSubmitStatus::ShutDown);
	Env.TestRefused(TEXT("Path after the shutdown"), Runtime.SubmitPath(Path), ECustomNavSubmitStatus::ShutDown);
	Env.TestNothingHeld(TEXT("After the shutdown"));
	Runtime.Shutdown();
	return FCustomNavRuntimeTestProcess::FinishChild(*this, true);
}

// ---------------------------------------------------------------------------------------------------------------------
// Full queues and two busy workers: every request ends at once, before the workers do
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeShutdownSaturatedTest, "CustomNavigation.Runtime.ShutdownSaturated",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeShutdownSaturatedTest::RunTest(const FString& Parameters)
{
	if (!FCustomNavRuntimeTestProcess::IsChild(*this))
	{
		return FCustomNavRuntimeTestProcess::Start(*this);
	}
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("Published"));
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	FCustomNavRuntimeConfig Config;
	Config.MaxPathRequests = 500;
	Config.MaxBuildRequests = 16;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config) || !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)).IsValid())
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Env.GetGate().HoldQueries();
	TArray<FCustomNavRequestHandle> Paths;
	for (int32 Index = 0; Index < Config.MaxPathRequests; ++Index)
	{
		Paths.Add(Runtime.SubmitPath(Path).Handle);
	}
	Env.TestRefused(TEXT("The path queue is full"), Runtime.SubmitPath(Path), ECustomNavSubmitStatus::QueueFull);
	const FName QueuedName(TEXT("Queued"));
	Env.GetGate().HoldBake(FCustomNavRegionKey(FName(QueuedName, 1)), FIntPoint(0, 0));
	TArray<FCustomNavRequestHandle> Builds;
	for (int32 Number = 1; Number <= Config.MaxBuildRequests; ++Number)
	{
		const FCustomNavRegionKey QueuedKey(FName(QueuedName, Number));
		Builds.Add(Runtime.SubmitRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(QueuedKey, Center)).Handle);
	}
	Env.TestRefused(TEXT("The build queue is full"),
		Runtime.SubmitRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)),
		ECustomNavSubmitStatus::QueueFull);
	TestTrue(TEXT("A query is held"), Env.GetGate().WaitForHeldQuery());
	TestTrue(TEXT("A bake is held"), Env.GetGate().WaitForHeldBake());

	FCustomNavRuntimeShutdownCall Call(Runtime);
	TestTrue(TEXT("The shutdown started"), Call.Start());
	const TArray<FCustomNavPathCompletion> PathResults = Env.WaitForPaths(TEXT("Queries"), Paths);
	const TArray<FCustomNavBuildCompletion> BuildResults = Env.WaitForBuilds(TEXT("Builds"), Builds);
	TestFalse(TEXT("The results did not wait for the held query"), Call.HasReturned());
	Env.GetGate().ReleaseAll();
	Call.Join();

	FCustomNavRuntimeBurst::TestOneResultEach(*this, TEXT("Queries"), Paths, PathResults);
	FCustomNavRuntimeBurst::TestOneResultEach(*this, TEXT("Builds"), Builds, BuildResults);
	for (const FCustomNavPathCompletion& Completion : PathResults)
	{
		Env.TestCancelled(TEXT("Queued query"), Completion.Result);
	}
	for (const FCustomNavBuildCompletion& Completion : BuildResults)
	{
		Env.TestBuild(Completion.Key.ToString(), Completion, ECustomNavBuildStatus::Cancelled, false);
	}
	TestEqual(TEXT("The queued regions were not started"), Env.GetGate().GetBakes().Num(),
		FCustomNavTileTestEnv::NumTiles + 1);
	TestEqual(TEXT("No region is left"), Runtime.GetStats().NumRegions, 0);
	Env.TestNothingHeld(TEXT("After the shutdown"));
	return FCustomNavRuntimeTestProcess::FinishChild(*this, true);
}

// ---------------------------------------------------------------------------------------------------------------------
// A shutdown cuts a running bake short, and its region is not published afterwards
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeShutdownRunningBakeTest,
	"CustomNavigation.Runtime.ShutdownRunningBake", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeShutdownRunningBakeTest::RunTest(const FString& Parameters)
{
	if (!FCustomNavRuntimeTestProcess::IsChild(*this))
	{
		return FCustomNavRuntimeTestProcess::Start(*this);
	}

	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("ShutdownRunningBake"));
	const FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	// The last tile, so the region would be published right after this bake.
	Env.GetGate().HoldBake(Key, FIntPoint(1, 1));
	const FCustomNavRequestHandle Build = Env.TestAccepted(TEXT("Build"), Runtime.SubmitRegion(Region));
	if (!TestTrue(TEXT("The last bake is held"), Env.GetGate().WaitForHeldBake()))
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}
	FCustomNavRuntimeShutdownCall Call(Runtime);
	if (!TestTrue(TEXT("The shutdown started"), Call.Start()))
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}

	// A healthy shutdown returns while the gate is still held because it cancelled the bake.
	constexpr uint32 ShutdownTimeoutMs = 30000;
	const bool bHasReturned = Call.WaitForReturn(ShutdownTimeoutMs);
	TestTrue(TEXT("Shutdown cancelled the held bake"), bHasReturned);
	Env.GetGate().ReleaseAll();
	Call.Join();

	Env.TestBuild(TEXT("Build"), Env.WaitForBuild(TEXT("Build"), Build), ECustomNavBuildStatus::Cancelled, false);
	TestFalse(TEXT("Nothing is published late"), Runtime.GetCurrentMesh(Key).IsValid());
	TestEqual(TEXT("No bake followed"), Env.GetGate().GetBakes().Num(), FCustomNavTileTestEnv::NumTiles);
	Env.TestNothingHeld(TEXT("After the shutdown"));
	return FCustomNavRuntimeTestProcess::FinishChild(*this, bHasReturned);
}

// ---------------------------------------------------------------------------------------------------------------------
// A shutdown at any point of a real build ends it exactly once
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeShutdownAnytimeTest, "CustomNavigation.Runtime.ShutdownAnytime", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeShutdownAnytimeTest::RunTest(const FString& Parameters)
{
	if (!FCustomNavRuntimeTestProcess::IsChild(*this))
	{
		return FCustomNavRuntimeTestProcess::Start(*this);
	}
	constexpr int32 NumRounds = 40;
	/** The delays of the rounds spread over the few milliseconds the build takes. */
	constexpr float DelayStepSeconds = 0.00025f;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("ShutdownAnytime"));
	const FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	int32 NumCancelled = 0;
	for (int32 Round = 0; Round < NumRounds; ++Round)
	{
		FCustomNavRuntimeTestEnv Env(*this);
		if (!Env.Init())
		{
			return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
		}
		const FCustomNavRequestHandle Build = Env.TestAccepted(TEXT("Build"), Env.GetRuntime().SubmitRegion(Region));
		FPlatformProcess::Sleep(Round * DelayStepSeconds);
		Env.GetRuntime().Shutdown();
		const ECustomNavBuildStatus Status = Env.WaitForBuild(TEXT("Build"), Build).Status;
		TestTrue(TEXT("The build finished or was cancelled"),
			Status == ECustomNavBuildStatus::Success || Status == ECustomNavBuildStatus::Cancelled);
		TestFalse(TEXT("No mesh is left"), Env.GetRuntime().GetCurrentMesh(Key).IsValid());
		NumCancelled += Status == ECustomNavBuildStatus::Cancelled ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("%d of %d builds were cancelled"), NumCancelled, NumRounds));
	return FCustomNavRuntimeTestProcess::FinishChild(*this, true);
}

#endif
