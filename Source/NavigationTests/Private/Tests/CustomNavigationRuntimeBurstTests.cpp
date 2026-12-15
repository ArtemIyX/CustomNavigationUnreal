// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeBurst.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Misc/AutomationTest.h"
#include "HAL/PlatformTime.h"
#include "HAL/UnrealMemory.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// 10,000 queries that nobody collects stop at the request limit, and every accepted one yields one result
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimePathBurstTest, "CustomNavigation.Runtime.PathBurst", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimePathBurstTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("PathBurst"));
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	FCustomNavRuntimeConfig Config;
	Config.MaxPathRequests = 1000;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config) || !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)).IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();

	// The worker is stopped, so the burst could not end if a full queue made a submission wait for it.
	Env.GetGate().HoldQueries();
	FCustomNavRuntimeBurst Burst(Runtime, Config);
	for (int32 Index = 0; Index < FCustomNavRuntimeBurst::NumSubmissions; ++Index)
	{
		Burst.Add(Runtime.SubmitPath(Path));
	}
	Burst.TestAnswers(*this, TEXT("Burst"));
	TestEqual(TEXT("Accepted up to the limit"), Burst.GetAccepted().Num(), Config.MaxPathRequests);

	Env.GetGate().ReleaseQueries();
	const TArray<FCustomNavPathCompletion> Completions = Env.WaitForPaths(TEXT("Burst"), Burst.GetAccepted());
	FCustomNavRuntimeBurst::TestOneResultEach(*this, TEXT("Burst"), Burst.GetAccepted(), Completions);
	int32 NumComplete = 0;
	for (const FCustomNavPathCompletion& Completion : Completions)
	{
		NumComplete += Completion.Result.Status == ECustomNavPathStatus::Complete ? 1 : 0;
	}
	TestEqual(TEXT("Every accepted query found its route"), NumComplete, Completions.Num());
	TArray<FCustomNavRequestHandle> Collected = Burst.GetAccepted();
	TArray<FCustomNavPathCompletion> Repeated;
	Runtime.CollectPaths(Collected, Repeated);
	TestTrue(TEXT("A collected handle yields nothing more"), Repeated.IsEmpty() && Collected.IsEmpty());
	Env.TestNothingHeld(TEXT("After the burst"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The same burst against the memory limit, while the worker runs and finished routes wait for the consumer
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimePathMemoryTest, "CustomNavigation.Runtime.PathMemory", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimePathMemoryTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("PathMemory"));
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	FCustomNavRuntimeConfig Config;
	Config.MaxPathRequests = FCustomNavRuntimeBurst::NumSubmissions;
	Config.MaxPathResultBytes = 64 * 1024;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config) || !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)).IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	FCustomNavRuntimeBurst Burst(Runtime, Config);
	for (int32 Index = 0; Index < FCustomNavRuntimeBurst::NumSubmissions; ++Index)
	{
		Burst.Add(Runtime.SubmitPath(Path));
	}
	Burst.TestAnswers(*this, TEXT("Burst"));
	const TArray<FCustomNavPathCompletion> Completions = Env.WaitForPaths(TEXT("Burst"), Burst.GetAccepted());
	FCustomNavRuntimeBurst::TestOneResultEach(*this, TEXT("Burst"), Burst.GetAccepted(), Completions);
	Env.TestNothingHeld(TEXT("After the burst"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// 10,000 region updates that nobody collects stop at the build limit; the last accepted one is published
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeBuildBurstTest, "CustomNavigation.Runtime.BuildBurst", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeBuildBurstTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("BuildBurst"));
	FCustomNavRuntimeConfig Config;
	Config.MaxBuildRequests = 32;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	Env.GetGate().HoldBake(Key, FIntPoint(1, 1));
	FCustomNavRuntimeBurst Burst(Runtime, Config);
	Burst.Add(Runtime.SubmitRegion(Region));
	const FCustomNavRegionUpdateRequest Update = FCustomNavRuntimeTestScene::MakeUpdate(
		Key, Region.Geometry, FCustomNavRuntimeTestScene::MakeRouteObstacle(Center));
	for (int32 Index = 1; Index < FCustomNavRuntimeBurst::NumSubmissions; ++Index)
	{
		Burst.Add(Runtime.SubmitUpdate(Update));
	}
	Burst.TestAnswers(*this, TEXT("Burst"));
	TestEqual(TEXT("Accepted up to the limit"), Burst.GetAccepted().Num(), Config.MaxBuildRequests);

	Env.GetGate().ReleaseBakes();
	const TArray<FCustomNavBuildCompletion> Completions = Env.WaitForBuilds(TEXT("Burst"), Burst.GetAccepted());
	FCustomNavRuntimeBurst::TestOneResultEach(*this, TEXT("Burst"), Burst.GetAccepted(), Completions);
	int32 NumSuperseded = 0;
	for (const FCustomNavBuildCompletion& Completion : Completions)
	{
		NumSuperseded += Completion.Status == ECustomNavBuildStatus::Superseded ? 1 : 0;
		if (Completion.Handle == Burst.GetAccepted().Last())
		{
			Env.TestBuild(TEXT("Last accepted"), Completion, ECustomNavBuildStatus::Success, true);
		}
	}
	TestEqual(TEXT("The others were superseded"), NumSuperseded, Config.MaxBuildRequests - 1);
	Env.TestNothingHeld(TEXT("After the burst"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeCollectBuildBlocksTest, "CustomNavigation.Runtime.CollectBuildBlocks",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeCollectBuildBlocksTest::RunTest(const FString& Parameters)
{
	constexpr int32 UnknownHandlesPerGap = 512;
	const FCustomNavRegionKey Key(TEXT("CollectBuildBlocks"));
	const FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, FVector::ZeroVector);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Env.GetGate().HoldBake(Key, FIntPoint(0, 0));
	const FCustomNavRequestHandle First = Env.TestAccepted(TEXT("First build"), Runtime.SubmitRegion(Region));
	const FCustomNavRequestHandle Second = Env.TestAccepted(TEXT("Second build"), Runtime.SubmitRegion(Region));
	if (!TestTrue(TEXT("A bake is held"), Env.GetGate().WaitForHeldBake()))
	{
		return false;
	}

	TArray<FCustomNavRequestHandle> Pending;
	Pending.SetNum(2 * UnknownHandlesPerGap + 2);
	Pending[0] = Second;
	Pending[UnknownHandlesPerGap] = First;
	Pending.Last() = First;
	TArray<FCustomNavBuildCompletion> Completions;
	Runtime.CollectBuilds(Pending, Completions);
	TestTrue(TEXT("Only the unfinished build remains"), Pending == TArray<FCustomNavRequestHandle>{Second});
	if (TestEqual(TEXT("The finished build was collected once"), Completions.Num(), 1))
	{
		TestTrue(TEXT("Completion identifies the superseded build"), Completions[0].Handle == First);
		Env.TestBuild(TEXT("First build"), Completions[0], ECustomNavBuildStatus::Superseded, false);
	}

	Env.GetGate().ReleaseBakes();
	Env.TestBuild(
		TEXT("Second build"), Env.WaitForBuild(TEXT("Second build"), Second), ECustomNavBuildStatus::Success, true);
	Env.TestNothingHeld(TEXT("Both completions were collected"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeWaypointBlockTest, "CustomNavigation.Runtime.WaypointBlock", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeWaypointBlockTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("WaypointBlock"));
	const FVector Center = FVector::ZeroVector;
	FCustomNavRuntimeConfig Config;
	Config.MaxPathResultBytes = FCustomNavRuntimeConfig::EstimatePathResultBytes(1);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config) || !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)).IsValid())
	{
		return false;
	}

	FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	Path.Request.Goal = Path.Request.Start;
	Path.Request.Limits.MaxWaypoints = 1;
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavRequestHandle Handle = Env.TestAccepted(TEXT("One waypoint"), Runtime.SubmitPath(Path));
	constexpr double FinishTimeoutSeconds = 30.0;
	constexpr float PollSeconds = 0.001f;
	const double Deadline = FPlatformTime::Seconds() + FinishTimeoutSeconds;
	while (!Runtime.IsPathFinishedForTesting(Handle) && FPlatformTime::Seconds() < Deadline)
	{
		FPlatformProcess::SleepNoStats(PollSeconds);
	}
	if (!TestTrue(TEXT("One-waypoint query completed"), Runtime.IsPathFinishedForTesting(Handle)))
	{
		return false;
	}

	TArray<FVector> Sample;
	Sample.Reserve(1);
	const SIZE_T AllocatorBytes = FMemory::GetAllocSize(Sample.GetData());
	const int64 AllocatedBytes = AllocatorBytes != 0 ? static_cast<int64>(AllocatorBytes)
													 : FCustomNavRuntimeConfig::EstimatePathResultBytes(Sample.Max());
	TestEqual(
		TEXT("The finished route still owns the allocator block"), Runtime.GetStats().PathResultBytes, AllocatedBytes);
	Env.TestRefused(
		TEXT("A second waypoint block cannot fit"), Runtime.SubmitPath(Path), ECustomNavSubmitStatus::QueueFull);
	const FCustomNavPathResult Result = Env.WaitForPath(TEXT("One waypoint"), Handle);
	TestEqual(TEXT("Route status"), Result.Status, ECustomNavPathStatus::Complete);
	TestEqual(TEXT("Route has one waypoint"), Result.Waypoints.Num(), 1);
	Env.TestNothingHeld(TEXT("Waypoint storage transferred to the caller"));
	return true;
}

#endif
