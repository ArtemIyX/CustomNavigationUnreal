// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// The resident tile limit holds for the whole runtime, and a swap within one request fits
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencyTileLimitTest, "CustomNavigation.Residency.TileLimit", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencyTileLimitTest::RunTest(const FString& Parameters)
{
	constexpr int32 MaxResidentTiles = 2;
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FIntPoint& East = FCustomNavResidencyTestScene::East;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("TileLimit"));
	const FCustomNavRegionKey Second(TEXT("Second"));
	const FCustomNavResidencyTestScene::FCoords AllTiles = {West, Middle, East};
	FCustomNavRuntimeConfig Config;
	Config.MaxResidentTiles = MaxResidentTiles;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	static_cast<void>(
		Env.BuildRegion(FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyTestScene::RowSize)));
	static_cast<void>(Env.BuildRegion(
		FCustomNavResidencyTestScene::MakeRegion(Second, Origin, FCustomNavResidencyTestScene::RowSize)));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Load up to the limit"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, AllTiles, {West, Middle}), ECustomNavBuildStatus::Success);

	Env.TestRefused(TEXT("One tile past the limit"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {East})),
		ECustomNavSubmitStatus::QueueFull);
	Env.TestRefused(TEXT("Another region shares the limit"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Second, Origin, AllTiles, {West})),
		ECustomNavSubmitStatus::QueueFull);
	FCustomNavTileResidencyRequest Swap = FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {East});
	Swap.UnloadTiles.Add(West);
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Swap the west for the east"), Swap, ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("Swapped"), Runtime.GetCurrentMesh(Key), {Middle, East});
	TestEqual(TEXT("Still at the limit"), Runtime.GetStats().NumResidentTiles, MaxResidentTiles);

	TestTrue(TEXT("Region removed"), Runtime.RemoveRegion(Key));
	TestEqual(TEXT("Removing a region frees its tiles"), Runtime.GetStats().NumResidentTiles, 0);
	FCustomNavResidencyTestScene::Apply(Env, TEXT("The other region loads now"),
		FCustomNavResidencyTestScene::MakeLoad(Second, Origin, AllTiles, {West}), ECustomNavBuildStatus::Success);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A reader that keeps an old snapshot stops new builds at the retained mesh limit, but not unloads, and capacity returns
// once the snapshot is released
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencyStalledReaderTest, "CustomNavigation.Residency.StalledReader", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencyStalledReaderTest::RunTest(const FString& Parameters)
{
	// Any snapshot that is still held after it was replaced fills the budget.
	constexpr int64 MaxRetainedMeshBytes = 1;
	constexpr int32 NumRefusedLoads = 3;
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FIntPoint& East = FCustomNavResidencyTestScene::East;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("StalledReader"));
	FCustomNavRuntimeConfig Config;
	Config.MaxRetainedMeshBytes = MaxRetainedMeshBytes;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	FCustomNavRuntimeTestGate& Gate = Env.GetGate();
	static_cast<void>(
		Env.BuildRegion(FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyTestScene::RowSize)));
	// The test keeps no mesh pointer of its own, so only the stalled reader holds the snapshot.
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Load the west and middle"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West, Middle, East}, {West, Middle}),
		ECustomNavBuildStatus::Success);

	Gate.HoldQueries();
	const FCustomNavPathSubmission Path =
		FCustomNavResidencyTestScene::MakePath(Key, FCustomNavResidencyTestScene::GetTileCenter(Origin, West),
			FCustomNavResidencyTestScene::GetTileCenter(Origin, Middle));
	const FCustomNavRequestHandle Reader = Env.TestAccepted(TEXT("Stalled reader"), Runtime.SubmitPath(Path));
	TestTrue(TEXT("The reader holds its snapshot"), Gate.WaitForHeldQuery());
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Load the east"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {East}), ECustomNavBuildStatus::Success);
	TestTrue(TEXT("The replaced snapshot is retained"), Runtime.GetStats().RetainedMeshBytes > 0);
	for (int32 Attempt = 0; Attempt < NumRefusedLoads; ++Attempt)
	{
		Env.TestRefused(TEXT("A change that builds while the snapshot is retained"),
			Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {Middle}, {})),
			ECustomNavSubmitStatus::QueueFull);
	}
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Unload the east"),
		FCustomNavResidencyTestScene::MakeUnload(Key, {East}), ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Unload the middle"),
		FCustomNavResidencyTestScene::MakeUnload(Key, {Middle}), ECustomNavBuildStatus::Success);

	Gate.ReleaseQueries();
	// The current-only policy drops an answer computed on a mesh that was replaced meanwhile.
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Stalled reader"),
		Env.WaitForPath(TEXT("Stalled reader"), Reader), ECustomNavPathStatus::MeshUnavailable);
	TestTrue(TEXT("The snapshot is released"), FCustomNavResidencyTestScene::WaitForRetainedMeshes(Runtime));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Load once the snapshot is released"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {Middle, East}), ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::TestTiles(
		*this, TEXT("Loaded again"), Runtime.GetCurrentMesh(Key), {West, Middle, East});
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// With the build table full, unloads are still accepted, the runtime still stops, and every request gets a result
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencySaturationTest, "CustomNavigation.Residency.Saturation", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencySaturationTest::RunTest(const FString& Parameters)
{
	constexpr int32 MaxBuildRequests = 2;
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FIntPoint& East = FCustomNavResidencyTestScene::East;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("Saturation"));
	FCustomNavRuntimeConfig Config;
	Config.MaxBuildRequests = MaxBuildRequests;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	FCustomNavRuntimeTestGate& Gate = Env.GetGate();
	static_cast<void>(
		Env.BuildRegion(FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyTestScene::RowSize)));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Load the west and middle"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West, Middle, East}, {West, Middle}),
		ECustomNavBuildStatus::Success);

	// Every bake of the east tile waits, so neither request finishes and both keep their records.
	Gate.HoldBake(Key, East);
	TArray<FCustomNavRequestHandle> Handles;
	Handles.Add(Env.TestAccepted(TEXT("Load the east"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {East}))));
	TestTrue(TEXT("The load is paused"), Gate.WaitForHeldBake());
	Handles.Add(Env.TestAccepted(TEXT("Change the east"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {East}, {}))));
	TestTrue(TEXT("The change is paused"), Gate.WaitForHeldBake());
	Env.TestRefused(TEXT("A load into the full table"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West}, {})),
		ECustomNavSubmitStatus::QueueFull);
	Handles.Add(Env.TestAccepted(TEXT("An unload into the full table"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeUnload(Key, {Middle}))));
	TestEqual(TEXT("The unload went past the table limit"), Runtime.GetStats().NumBuildRequests, MaxBuildRequests + 1);

	Runtime.Shutdown();
	for (const FCustomNavRequestHandle& Handle : Handles)
	{
		const ECustomNavBuildStatus Status = Env.WaitForBuild(TEXT("After the shutdown"), Handle).Status;
		TestTrue(TEXT("Every request has a terminal result"),
			Status == ECustomNavBuildStatus::Superseded || Status == ECustomNavBuildStatus::Cancelled);
	}
	TestEqual(TEXT("Every record was collected"), Runtime.GetStats().NumBuildRequests, 0);
	Env.TestRefused(TEXT("After the shutdown"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeUnload(Key, {West})),
		ECustomNavSubmitStatus::ShutDown);
	return true;
}

#endif
