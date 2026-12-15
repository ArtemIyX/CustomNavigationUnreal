// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeBurst.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A large array of handles is collected in blocks: finished, unfinished and unknown ones may be mixed in any of them
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeCollectManyTest, "CustomNavigation.Runtime.CollectMany", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeCollectManyTest::RunTest(const FString& Parameters)
{
	constexpr int32 NumQueries = 1000;
	constexpr int32 CancelEvery = 3;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("CollectMany"));
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)).IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Env.GetGate().HoldQueries();
	TArray<FCustomNavRequestHandle> Mixed;
	TArray<FCustomNavRequestHandle> Cancelled;
	TArray<FCustomNavRequestHandle> Unfinished;
	const TArray<FCustomNavRequestHandle> Handles = Env.SubmitPaths(TEXT("Query"), Path, NumQueries);
	for (int32 Index = 0; Index < NumQueries; ++Index)
	{
		Mixed.Add(Handles[Index]);
		Mixed.Add(FCustomNavRequestHandle());
		if (Index % CancelEvery != 0)
		{
			Unfinished.Add(Handles[Index]);
			continue;
		}
		Cancelled.Add(Handles[Index]);
		TestTrue(TEXT("Cancelled"), Runtime.Cancel(Handles[Index]));
	}

	TArray<FCustomNavPathCompletion> Completions;
	Runtime.CollectPaths(Mixed, Completions);
	FCustomNavRuntimeBurst::TestOneResultEach(*this, TEXT("Finished"), Cancelled, Completions);
	TestTrue(TEXT("Only the unfinished handles remain, in order"), Mixed == Unfinished);

	Env.GetGate().ReleaseQueries();
	FCustomNavRuntimeBurst::TestOneResultEach(
		*this, TEXT("Unfinished"), Unfinished, Env.WaitForPaths(TEXT("Unfinished"), Mixed));
	Env.TestNothingHeld(TEXT("After everything was collected"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Queries that were cancelled and collected leave their place to new ones at once, also while the worker is busy
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeCancelReuseTest, "CustomNavigation.Runtime.CancelReuse", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeCancelReuseTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("CancelReuse"));
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	FCustomNavRuntimeConfig Config;
	Config.MaxPathRequests = 8;
	Config.NumQueryWorkers = 1;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config) || !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)).IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Env.GetGate().HoldQueries();
	TArray<FCustomNavRequestHandle> Kept = Env.SubmitPaths(TEXT("Running"), Path, 1);
	if (!TestTrue(TEXT("The first query is held"), Env.GetGate().WaitForHeldQuery()))
	{
		return false;
	}
	// Each round keeps one query and leaves the worker blocked, so only compaction can remove the cancelled IDs.
	constexpr int32 MaxQueuesWithStaleIds = 2;
	const int32 MaxRetainedIds = MaxQueuesWithStaleIds * Config.MaxPathRequests;
	while (Kept.Num() < Config.MaxPathRequests)
	{
		TArray<FCustomNavRequestHandle> Cancelled =
			Env.SubmitPaths(TEXT("Round"), Path, Config.MaxPathRequests - Kept.Num());
		Env.TestRefused(TEXT("One too many"), Runtime.SubmitPath(Path), ECustomNavSubmitStatus::QueueFull);
		Kept.Add(Cancelled[0]);
		Cancelled.RemoveAt(0);
		for (const FCustomNavRequestHandle& Handle : Cancelled)
		{
			TestTrue(TEXT("Cancelled"), Runtime.Cancel(Handle));
		}
		FCustomNavRuntimeBurst::TestOneResultEach(
			*this, TEXT("Cancelled"), Cancelled, Env.WaitForPaths(TEXT("Cancelled"), Cancelled));
		const int32 NumQueuedIds = Runtime.GetStats().NumQueuedPathIdsForTesting;
		TestTrue(TEXT("The queue compacts stale IDs while the worker is blocked"), NumQueuedIds <= MaxRetainedIds);
	}

	Env.GetGate().ReleaseQueries();
	FCustomNavRuntimeBurst::TestOneResultEach(*this, TEXT("Kept"), Kept, Env.WaitForPaths(TEXT("Kept"), Kept));
	TestTrue(TEXT("Only the kept queries ran, in submission order"), Env.GetGate().GetQueries() == Kept);
	Env.TestNothingHeld(TEXT("After everything was collected"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeCollectDuplicateTest, "CustomNavigation.Runtime.CollectDuplicate", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeCollectDuplicateTest::RunTest(const FString& Parameters)
{
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	FCustomNavRuntimeTestGate& Gate = Env.GetGate();
	Gate.HoldQueries();
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(
		FCustomNavRegionKey(TEXT("CollectDuplicate")), FVector::ZeroVector);
	const FCustomNavRequestHandle Handle = Env.TestAccepted(TEXT("Query"), Runtime.SubmitPath(Path));
	if (!TestTrue(TEXT("Query is held"), Gate.WaitForHeldQuery()))
	{
		return false;
	}

	constexpr int32 HandleSlots = 512;
	TArray<FCustomNavRequestHandle> Pending;
	Pending.SetNum(HandleSlots);
	Pending[0] = Handle;
	Pending.Last() = Handle;
	Gate.CancelOnNextCollectionBlock(Runtime, Handle);
	TArray<FCustomNavPathCompletion> Results;
	Runtime.CollectPaths(Pending, Results);
	TestTrue(TEXT("A collected handle cannot also remain pending"), Pending.IsEmpty());
	if (TestEqual(TEXT("One completion"), Results.Num(), 1))
	{
		Env.TestCancelled(TEXT("Cancelled between blocks"), Results[0].Result);
	}
	Gate.ReleaseQueries();
	return true;
}

#endif
