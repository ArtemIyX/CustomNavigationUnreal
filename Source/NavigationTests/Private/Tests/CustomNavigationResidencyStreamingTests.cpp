// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationResidencyStreamingScene.h"
#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A window of tiles streamed across a grid publishes one step per request and ends as if loaded in one go; the log
// records bake, assembly and publication times and the memory held after every step
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencyStreamingTest, "CustomNavigation.Residency.Streaming", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencyStreamingTest::RunTest(const FString& Parameters)
{
	constexpr double MillisecondsPerSecond = 1000.0;
	constexpr int32 GridRows = FCustomNavResidencyStreamingScene::GridRows;
	constexpr int32 MiddleRow = GridRows / 2;
	constexpr int32 LastWindowColumn = FCustomNavResidencyStreamingScene::LastWindowColumn;
	constexpr int32 WindowColumns = FCustomNavResidencyStreamingScene::WindowColumns;
	const FVector Origin = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("Streaming"));
	const FCustomNavRegionKey Reference(TEXT("Reference"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	static_cast<void>(Env.BuildRegion(
		FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyStreamingScene::GridSize)));

	for (int32 First = 0; First <= LastWindowColumn; ++First)
	{
		const FString What = FString::Printf(TEXT("Window at column %d"), First);
		const FCustomNavTileResidencyRequest Request =
			First == 0 ? FCustomNavResidencyStreamingScene::MakeWindow(Key, Origin, First)
					   : FCustomNavResidencyStreamingScene::MakeStep(Key, Origin, First);
		const double StartSeconds = FPlatformTime::Seconds();
		FCustomNavResidencyTestScene::Apply(Env, What, Request, ECustomNavBuildStatus::Success);
		const double LatencyMs = (FPlatformTime::Seconds() - StartSeconds) * MillisecondsPerSecond;
		const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
		FCustomNavResidencyTestScene::TestTiles(
			*this, What, Mesh, FCustomNavResidencyStreamingScene::GetColumns(First, First + WindowColumns - 1));
		if (!Mesh.IsValid())
		{
			return false;
		}
		const int32 NumEntering = First == 0 ? WindowColumns * GridRows : GridRows;
		TestEqual(
			FString::Printf(TEXT("%s: bakes only the entering tiles"), *What), Mesh->NumRebuiltTiles(), NumEntering);
		FCustomNavResidencyStreamingScene::LogStep(*this, What, *Mesh, Runtime.GetStats(), LatencyMs);
	}

	const FIntPoint WindowStart(LastWindowColumn, MiddleRow);
	const FIntPoint WindowEnd(LastWindowColumn + WindowColumns - 1, MiddleRow);
	const FCustomNavPathSubmission Across =
		FCustomNavResidencyTestScene::MakePath(Key, FCustomNavResidencyTestScene::GetTileCenter(Origin, WindowStart),
			FCustomNavResidencyTestScene::GetTileCenter(Origin, WindowEnd));
	FCustomNavPathTestChecks::TestCompleteRoute(
		*this, TEXT("Across the window"), Env.FindPath(TEXT("Across the window"), Across), Across.Request);
	static_cast<void>(Env.BuildRegion(
		FCustomNavResidencyTestScene::MakeRegion(Reference, Origin, FCustomNavResidencyStreamingScene::GridSize)));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Reference"),
		FCustomNavResidencyStreamingScene::MakeWindow(Reference, Origin, LastWindowColumn),
		ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::TestSameMesh(
		*this, TEXT("Streamed against loaded at once"), Runtime.GetCurrentMesh(Key), Runtime.GetCurrentMesh(Reference));
	TestFalse(TEXT("No worker ran on the game thread"), Env.GetGate().HasUsedGameThread());

	TestTrue(TEXT("Region removed"), Runtime.RemoveRegion(Key));
	TestTrue(TEXT("Reference removed"), Runtime.RemoveRegion(Reference));
	TestTrue(TEXT("No replaced mesh is retained"), FCustomNavResidencyTestScene::WaitForRetainedMeshes(Runtime));
	Env.TestNothingHeld(TEXT("After the regions were removed"));
	TestEqual(TEXT("No tile cache is left"), Runtime.GetStats().TileCacheBytes, static_cast<int64>(0));
	return true;
}

#endif
