// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeBurst.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestProcess.h"
#include "Tests/CustomNavigationRuntimeTileScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A shutdown between preparing a tile's input and admitting it refuses the request; an accepted one ends exactly once
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeTileStopRaceTest, "CustomNavigation.Runtime.TileStopRace", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileStopRaceTest::RunTest(const FString& Parameters)
{
	if (!FCustomNavRuntimeTestProcess::IsChild(*this))
	{
		return FCustomNavRuntimeTestProcess::Start(*this);
	}
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("TileStopRace"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center)))
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileLoadRequest Load = FCustomNavRuntimeTileScene::MakeLoad(
		FCustomNavRuntimeTileScene::MakeKey(
			Runtime, FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center), FIntPoint(0, 0)),
		FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(Center));
	FCustomNavTileLoadRequest Raced = Load;
	Raced.Key.Coord = FIntPoint(1, 0);
	Env.GetGate().HoldBake(Key, Load.Key.Coord);
	const FCustomNavSubmitResult Accepted = Runtime.SubmitTileLoad(Load);
	const FCustomNavRequestHandle Handle = Env.TestAccepted(TEXT("Accepted load"), Accepted);
	if (!TestTrue(TEXT("The accepted load is held"), Env.GetGate().WaitForHeldBake()))
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}

	// The shutdown runs on the submitting thread after the input is prepared and before admission locks the state.
	const int32 NumPrepared = Env.GetGate().GetNumPreparedGeometry();
	Env.GetGate().ShutdownOnNextGeometryPrepared(Runtime);
	Env.TestRefused(
		TEXT("Load raced by the shutdown"), Runtime.SubmitTileLoad(Raced), ECustomNavSubmitStatus::ShutDown);
	TestEqual(TEXT("The raced load reached admission"), Env.GetGate().GetNumPreparedGeometry(), NumPrepared + 1);

	const TArray<FCustomNavRequestHandle> Handles = {Handle};
	const TArray<FCustomNavTileCompletion> Completions = Env.WaitForTiles(TEXT("Accepted load"), Handles);
	FCustomNavRuntimeBurst::TestOneResultEach(*this, TEXT("Accepted load"), Handles, Completions);
	for (const FCustomNavTileCompletion& Completion : Completions)
	{
		Env.TestTile(TEXT("Accepted load"), Completion, ECustomNavBuildStatus::Cancelled);
	}
	TArray<FCustomNavRequestHandle> Again = Handles;
	TArray<FCustomNavTileCompletion> Twice;
	Runtime.CollectTiles(Again, Twice);
	TestEqual(TEXT("The result is delivered once"), Twice.Num(), 0);
	TestTrue(TEXT("The collected handle is unknown"), Again.IsEmpty());

	Env.TestRefused(TEXT("Load after the shutdown"), Runtime.SubmitTileLoad(Load), ECustomNavSubmitStatus::ShutDown);
	Env.TestRefused(TEXT("Update after the shutdown"),
		Runtime.SubmitTileUpdate(FCustomNavRuntimeTileScene::MakeUpdate(Load, Accepted.Generation)),
		ECustomNavSubmitStatus::ShutDown);
	Env.TestRefused(TEXT("Unload after the shutdown"),
		Runtime.SubmitTileUnload(FCustomNavRuntimeTileScene::MakeUnload(Load.Key, Accepted.Generation)),
		ECustomNavSubmitStatus::ShutDown);
	TestFalse(TEXT("Nothing is published late"), Runtime.GetCurrentMesh(Key).IsValid());
	Env.TestNothingHeld(TEXT("After the shutdown"));
	return FCustomNavRuntimeTestProcess::FinishChild(*this, true);
}

#endif
