// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Removing a region ends its build and its queries, also when a region with the same key follows
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeRemoveRegionTest, "CustomNavigation.Runtime.RemoveRegion", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeRemoveRegionTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("Removed"));
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.InitSerial())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	if (!Env.BuildRegion(Region).IsValid())
	{
		return false;
	}
	Env.GetGate().HoldQueries();
	const FCustomNavRequestHandle Running = Env.TestAccepted(TEXT("Running query"), Runtime.SubmitPath(Path));
	const FCustomNavRequestHandle Queued = Env.TestAccepted(TEXT("Queued query"), Runtime.SubmitPath(Path));
	TestTrue(TEXT("The first query is held"), Env.GetGate().WaitForHeldQuery());
	Env.GetGate().HoldBake(Key, FIntPoint(1, 1));
	const FCustomNavRequestHandle Rebuild = Env.TestAccepted(TEXT("Rebuild"), Runtime.SubmitRegion(Region));
	TestTrue(TEXT("The last tile is held"), Env.GetGate().WaitForHeldBake());

	TestTrue(TEXT("The region is removed"), Runtime.RemoveRegion(Key));
	TestFalse(TEXT("It is removed once"), Runtime.RemoveRegion(Key));
	TestEqual(TEXT("No region is left"), Runtime.GetStats().NumRegions, 0);
	Env.TestBuild(TEXT("Rebuild"), Env.WaitForBuild(TEXT("Rebuild"), Rebuild), ECustomNavBuildStatus::Cancelled, false);
	Env.TestRefused(TEXT("Update of a removed region"),
		Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, Region.Region.WorldBounds)),
		ECustomNavSubmitStatus::UnknownRegion);

	// The key returns, but the requests of the removed region belong to the old one.
	Env.GetGate().ReleaseBakes();
	TestTrue(TEXT("The key can be used again"), Env.BuildRegion(Region).IsValid());
	Env.GetGate().ReleaseQueries();
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Running query"), Env.WaitForPath(TEXT("Running query"), Running),
		ECustomNavPathStatus::MeshUnavailable);
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Queued query"), Env.WaitForPath(TEXT("Queued query"), Queued),
		ECustomNavPathStatus::MeshUnavailable);
	FCustomNavPathTestChecks::TestCompleteRoute(
		*this, TEXT("New region"), Env.FindPath(TEXT("New region"), Path), Path.Request);
	Env.TestNothingHeld(TEXT("After everything was collected"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A region submitted in another coordinate frame replaces the old one, and work in the old frame ends
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeFrameTest, "CustomNavigation.Runtime.CoordinateFrame", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeFrameTest::RunTest(const FString& Parameters)
{
	constexpr uint64 OldFrame = 7;
	constexpr uint64 NewFrame = 8;
	const FVector Center(50000.0, 0.0, 0.0);
	const FVector ShiftedCenter(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("Shifted"));
	FCustomNavPathSubmission OldPath = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	OldPath.CoordinateFrame = OldFrame;
	FCustomNavPathSubmission NewPath = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, ShiftedCenter);
	NewPath.CoordinateFrame = NewFrame;
	FCustomNavRegionBuildRequest OldRegion = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	OldRegion.CoordinateFrame = OldFrame;
	FCustomNavRegionBuildRequest NewRegion = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, ShiftedCenter);
	NewRegion.CoordinateFrame = NewFrame;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.BuildRegion(OldRegion).IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();

	Env.GetGate().HoldQueries();
	const FCustomNavRequestHandle OldRoute = Env.TestAccepted(TEXT("Old route"), Runtime.SubmitPath(OldPath));
	TestTrue(TEXT("The query is held"), Env.GetGate().WaitForHeldQuery());
	Env.GetGate().HoldBake(Key, FIntPoint(0, 0));
	const FCustomNavRequestHandle OldBuild = Env.TestAccepted(TEXT("Old build"), Runtime.SubmitRegion(OldRegion));
	TestTrue(TEXT("The build is held"), Env.GetGate().WaitForHeldBake());

	const FCustomNavRequestHandle NewBuild = Env.TestAccepted(TEXT("New build"), Runtime.SubmitRegion(NewRegion));
	Env.TestBuild(
		TEXT("Old build"), Env.WaitForBuild(TEXT("Old build"), OldBuild), ECustomNavBuildStatus::Superseded, false);
	Env.GetGate().ReleaseAll();
	Env.TestBuild(
		TEXT("New build"), Env.WaitForBuild(TEXT("New build"), NewBuild), ECustomNavBuildStatus::Success, true);
	TestEqual(TEXT("Still one region"), Runtime.GetStats().NumRegions, 1);

	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Query from before the shift"),
		Env.WaitForPath(TEXT("Old route"), OldRoute), ECustomNavPathStatus::MeshUnavailable);
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("New query in the old frame"),
		Env.FindPath(TEXT("New query in the old frame"), OldPath), ECustomNavPathStatus::MeshUnavailable);
	FCustomNavPathTestChecks::TestCompleteRoute(
		*this, TEXT("Query in the new frame"), Env.FindPath(TEXT("Query in the new frame"), NewPath), NewPath.Request);
	FCustomNavRegionUpdateRequest OldUpdate =
		FCustomNavRuntimeTestScene::MakeUpdate(Key, OldRegion.Geometry, OldRegion.Region.WorldBounds);
	OldUpdate.CoordinateFrame = OldFrame;
	Env.TestRefused(
		TEXT("Update in the old frame"), Runtime.SubmitUpdate(OldUpdate), ECustomNavSubmitStatus::UnknownRegion);
	return true;
}

#endif
