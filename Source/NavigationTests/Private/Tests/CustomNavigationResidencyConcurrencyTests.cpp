// Created by Stalker7274

#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A residency change accepted while another one was being planned is not lost, and the later one is checked against it
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencyInterleavedTest, "CustomNavigation.Residency.Interleaved", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencyInterleavedTest::RunTest(const FString& Parameters)
{
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FIntPoint& East = FCustomNavResidencyTestScene::East;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("Interleaved"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	FCustomNavRuntimeTestGate& Gate = Env.GetGate();
	static_cast<void>(
		Env.BuildRegion(FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyTestScene::RowSize)));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Load the west"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West, Middle, East}, {West}),
		ECustomNavBuildStatus::Success);

	// The east input is there when the load is captured and gone when it is applied.
	FCustomNavTileResidencyRequest RemoveEast = FCustomNavResidencyTestScene::MakeRequest(Key);
	RemoveEast.RemoveGeometry.Add(East);
	Gate.ChangeResidencyOnNextCapture(Runtime, RemoveEast);
	const FCustomNavSubmitResult LateLoad =
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {East}));
	Env.TestRefused(
		TEXT("A load planned before its input was removed"), LateLoad, ECustomNavSubmitStatus::MissingInput);
	const FCustomNavRequestHandle Removal = Gate.GetReplacementHandle();
	if (!TestTrue(TEXT("The removal was accepted in between"), Removal.IsValid()))
	{
		return false;
	}
	Env.TestBuild(TEXT("Removal"), Env.WaitForBuild(TEXT("Removal"), Removal), ECustomNavBuildStatus::Success, true);

	// Both loads land: the one accepted in between and the one planned before it.
	Gate.ChangeResidencyOnNextCapture(Runtime, FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {East}, {Middle}));
	const FCustomNavRequestHandle EastLoad = Env.TestAccepted(TEXT("Load the east"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {East})));
	const FCustomNavRequestHandle MiddleLoad = Gate.GetReplacementHandle();
	if (!TestTrue(TEXT("The middle load was accepted in between"), MiddleLoad.IsValid()))
	{
		return false;
	}
	Env.TestBuild(TEXT("Middle load"), Env.WaitForBuild(TEXT("Middle load"), MiddleLoad),
		ECustomNavBuildStatus::Superseded, false);
	Env.TestBuild(
		TEXT("East load"), Env.WaitForBuild(TEXT("East load"), EastLoad), ECustomNavBuildStatus::Success, true);
	FCustomNavResidencyTestScene::TestTiles(
		*this, TEXT("Both loads"), Runtime.GetCurrentMesh(Key), {West, Middle, East});
	TestEqual(TEXT("Every load is counted once"), Runtime.GetStats().NumResidentTiles, 3);
	return true;
}

#endif
