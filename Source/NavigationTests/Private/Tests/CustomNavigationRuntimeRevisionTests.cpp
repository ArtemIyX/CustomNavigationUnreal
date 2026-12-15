// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// An update that arrives during a rebuild replaces it, and the one publication holds both changes
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeSupersededTest, "CustomNavigation.Runtime.Superseded", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeSupersededTest::RunTest(const FString& Parameters)
{
	const FVector Center(400.0, 100.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("Superseded"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	const FCustomNavRegionMeshPtr First = Env.BuildRegion(Region);
	const int32 NumBakesBefore = Env.GetGate().GetBakes().Num();

	// The first box stands on the X seam and dirties both lower tiles. The builder is stopped between them.
	const FBox SeamBox = FCustomNavRuntimeTestScene::MakeObstacleBounds(
		Center - FVector(0.0, FCustomNavTileTestEnv::TileSize / 2.0, 0.0));
	Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(SeamBox));
	Env.GetGate().HoldBake(Key, FIntPoint(1, 0));
	const FCustomNavRequestHandle Replaced = Env.TestAccepted(TEXT("First update"),
		Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, SeamBox)));
	TestTrue(TEXT("The second tile is held"), Env.GetGate().WaitForHeldBake());

	// The second box changes the tile that is baked already and leaves the running bake alone.
	const FBox LateBox = FCustomNavRuntimeTestScene::MakeRouteObstacle(Center);
	Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(LateBox));
	const FCustomNavRequestHandle Final = Env.TestAccepted(TEXT("Second update"),
		Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, LateBox)));
	Env.TestBuild(TEXT("First update"), Env.WaitForBuild(TEXT("First update"), Replaced),
		ECustomNavBuildStatus::Superseded, false);
	TestFalse(TEXT("Nothing is published while a tile is missing"), Runtime.GetCurrentMesh(Key).IsValid());

	Env.GetGate().ReleaseBakes();
	const FCustomNavBuildCompletion Completion = Env.WaitForBuild(TEXT("Second update"), Final);
	Env.TestBuild(TEXT("Second update"), Completion, ECustomNavBuildStatus::Success, true);
	TestEqual(TEXT("Both tiles once and the changed one again"), Env.GetGate().GetBakes().Num() - NumBakesBefore, 3);
	const FCustomNavRegionMeshPtr Second = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("Published as the last revision"), Second.IsValid() && Second->Revision == Completion.Revision);
	TestTrue(TEXT("The earlier mesh is untouched"), First.IsValid() && First->Revision < Completion.Revision);
	Env.TestMatchesFreshBuild(TEXT("Superseded"), Region);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeSameGridRevisionTest, "CustomNavigation.Runtime.SameGridRevision", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeSameGridRevisionTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("SameGridRevision"));
	const FVector Center = FVector::ZeroVector;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavRegionBuildRequest Base = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	const FCustomNavSubmitResult Initial = Runtime.SubmitRegion(Base);
	const FCustomNavBuildCompletion Built =
		Env.WaitForBuild(TEXT("Initial"), Env.TestAccepted(TEXT("Initial"), Initial));
	Env.TestBuild(TEXT("Initial"), Built, ECustomNavBuildStatus::Success, true);
	TestEqual(TEXT("Submission exposes its revision"), Initial.Revision, Built.Revision);

	const double HalfTile = FCustomNavTileTestEnv::TileSize / 2.0;
	const FBox Left = FCustomNavRuntimeTestScene::MakeObstacleBounds(Center - FVector(HalfTile, HalfTile, 0.0));
	const FBox Right = FCustomNavRuntimeTestScene::MakeObstacleBounds(Center + FVector(HalfTile, HalfTile, 0.0));
	FCustomNavRegionBuildRequest Winner = Base;
	Winner.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(Right));
	FCustomNavRegionUpdateRequest First = FCustomNavRuntimeTestScene::MakeUpdate(Key, Base.Geometry, Left);
	First.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(Left));
	FCustomNavRegionUpdateRequest Second = FCustomNavRuntimeTestScene::MakeUpdate(Key, Winner.Geometry, Right);
	Second.ExpectedRevision = Initial.Revision;

	Env.GetGate().UpdateRegionOnNextGridCapture(Runtime, Second);
	Env.TestRefused(TEXT("An update that lost admission on the same grid"), Runtime.SubmitUpdate(First),
		ECustomNavSubmitStatus::StaleRevision);
	const FCustomNavBuildCompletion WinningBuild =
		Env.WaitForBuild(TEXT("Winning update"), Env.GetGate().GetReplacementHandle());
	Env.TestBuild(TEXT("The winning update"), WinningBuild, ECustomNavBuildStatus::Success, true);
	Env.TestMatchesFreshBuild(TEXT("Winning snapshot is intact"), Winner);

	First.ExpectedRevision = Initial.Revision;
	Env.TestRefused(
		TEXT("An update stale before entry"), Runtime.SubmitUpdate(First), ECustomNavSubmitStatus::StaleRevision);
	const FCustomNavRegionMeshPtr Current = Runtime.GetCurrentMesh(Key);
	return TestTrue(TEXT("The stale snapshot leaves the winning revision current"),
		Current.IsValid() && Current->Revision == WinningBuild.Revision);
}

// ---------------------------------------------------------------------------------------------------------------------
// A change of the tile that is being baked cuts the bake short and bakes the tile again
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeRunningBakeTest, "CustomNavigation.Runtime.RunningBakeReplaced", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeRunningBakeTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("RunningBake"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	Env.GetGate().HoldBake(Key, FIntPoint(0, 0));
	const FCustomNavRequestHandle Replaced = Env.TestAccepted(TEXT("Build"), Runtime.SubmitRegion(Region));
	TestTrue(TEXT("The first tile is held"), Env.GetGate().WaitForHeldBake());

	const FBox Obstacle = FCustomNavRuntimeTestScene::MakeRouteObstacle(Center);
	Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(Obstacle));
	const FCustomNavRequestHandle Final = Env.TestAccepted(
		TEXT("Update"), Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, Obstacle)));
	// The gate lets a bake go only when it is cancelled, so a second stop proves that the first bake was cut short.
	TestTrue(TEXT("The tile is started again"), Env.GetGate().WaitForHeldBake());
	Env.GetGate().ReleaseBakes();

	Env.TestBuild(TEXT("Build"), Env.WaitForBuild(TEXT("Build"), Replaced), ECustomNavBuildStatus::Superseded, false);
	Env.TestBuild(TEXT("Update"), Env.WaitForBuild(TEXT("Update"), Final), ECustomNavBuildStatus::Success, true);
	TestEqual(TEXT("One bake more than tiles"), Env.GetGate().GetBakes().Num(), FCustomNavTileTestEnv::NumTiles + 1);
	Env.TestMatchesFreshBuild(TEXT("Replaced bake"), Region);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// One failed tile fails the build: nothing is published, and the next update repairs every tile of it
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeFailedTileTest, "CustomNavigation.Runtime.FailedTile", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeFailedTileTest::RunTest(const FString& Parameters)
{
	const FVector Center(-500.0, 200.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("FailedTile"));
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	if (!Env.BuildRegion(Region).IsValid())
	{
		return false;
	}

	// Tile (0, 0) changes and bakes; tile (1, 1) gets a malformed chunk and fails after it.
	const FBox GoodBox = FCustomNavRuntimeTestScene::MakeRouteObstacle(Center);
	const FBox BrokenBox =
		FCustomNavRuntimeTestScene::MakeObstacleBounds(FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 1)));
	Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(GoodBox));
	FCustomNavRegionUpdateRequest BrokenUpdate = FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, GoodBox);
	const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> BrokenChunk =
		MakeShared<FCustomNavGeometryChunk, ESPMode::ThreadSafe>(*FCustomNavRuntimeTestScene::MakeBrokenBox(BrokenBox));
	constexpr int32 InvalidIndexCount = 3 * FCustomNavDiagnostics::MaxEntries;
	BrokenChunk->Indices.Init(BrokenChunk->Vertices.Num(), InvalidIndexCount);
	BrokenUpdate.Geometry.Add(BrokenChunk);
	BrokenUpdate.DirtyBounds.Add(BrokenBox);
	const FCustomNavRequestHandle Broken = Env.TestAccepted(TEXT("Broken"), Runtime.SubmitUpdate(BrokenUpdate));
	const FCustomNavBuildCompletion Failure = Env.WaitForBuild(TEXT("Broken"), Broken);
	Env.TestBuild(TEXT("Broken"), Failure, ECustomNavBuildStatus::InvalidInput, true);
	TestTrue(
		TEXT("The failed tile is reported"), Failure.Diagnostics.Contains(ECustomNavDiagnosticCode::TileBuildFailed));
	TestEqual(TEXT("Stored diagnostics are capped"), Failure.Diagnostics.Entries.Num(), FCustomNavDiagnostics::MaxEntries);
	TestEqual(TEXT("Errors still include dropped entries"), Failure.Diagnostics.ErrorCount, InvalidIndexCount + 1);
	TestFalse(TEXT("A failed build publishes nothing"), Runtime.GetCurrentMesh(Key).IsValid());
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("After the failure"),
		Env.FindPath(TEXT("After the failure"), Path), ECustomNavPathStatus::MeshUnavailable);

	// The repair names only the broken box; the good one has to arrive in the mesh too.
	const FCustomNavRequestHandle Repair = Env.TestAccepted(
		TEXT("Repair"), Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, BrokenBox)));
	Env.TestBuild(TEXT("Repair"), Env.WaitForBuild(TEXT("Repair"), Repair), ECustomNavBuildStatus::Success, true);
	const FCustomNavPathResult Route = Env.FindPath(TEXT("After the repair"), Path);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("After the repair"), Route, Path.Request);
	TestFalse(TEXT("After the repair: avoids the good box"),
		FCustomNavPathTestChecks::DoesRouteCross(Route.Waypoints, FCustomNavTileTestEnv::MakeRouteCheck(GoodBox)));
	Env.TestMatchesFreshBuild(TEXT("Repaired"), Region);
	Env.TestNothingHeld(TEXT("After the repair"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeQueuedReplacementOrderTest,
	"CustomNavigation.Runtime.QueuedReplacementOrder", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeQueuedReplacementOrderTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey BlockerKey(TEXT("Blocker"));
	const FCustomNavRegionKey ReplacedKey(TEXT("Replaced"));
	const FCustomNavRegionKey WaitingKey(TEXT("Waiting"));
	const FVector Center = FVector::ZeroVector;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	FCustomNavRuntimeTestGate& Gate = Env.GetGate();
	Gate.HoldBake(BlockerKey, FIntPoint::ZeroValue);
	const FCustomNavRequestHandle Blocker = Env.TestAccepted(
		TEXT("Blocker"), Runtime.SubmitRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(BlockerKey, Center)));
	if (!TestTrue(TEXT("The builder is holding the blocker"), Gate.WaitForHeldBake()))
	{
		Gate.ReleaseBakes();
		return false;
	}

	const FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(ReplacedKey, Center);
	const FCustomNavRequestHandle Original = Env.TestAccepted(TEXT("Original"), Runtime.SubmitRegion(Region));
	const FCustomNavRequestHandle Waiting = Env.TestAccepted(
		TEXT("Waiting"), Runtime.SubmitRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(WaitingKey, Center)));
	const FCustomNavRequestHandle Replacement = Env.TestAccepted(TEXT("Replacement"), Runtime.SubmitRegion(Region));
	Gate.ReleaseBakes();

	const FCustomNavBuildCompletion Superseded = Env.WaitForBuild(TEXT("Original"), Original);
	Env.TestBuild(TEXT("Original"), Superseded, ECustomNavBuildStatus::Superseded, false);
	Env.TestBuild(TEXT("Blocker"), Env.WaitForBuild(TEXT("Blocker"), Blocker), ECustomNavBuildStatus::Success, true);
	Env.TestBuild(TEXT("Waiting"), Env.WaitForBuild(TEXT("Waiting"), Waiting), ECustomNavBuildStatus::Success, true);
	const FCustomNavBuildCompletion Replaced = Env.WaitForBuild(TEXT("Replacement"), Replacement);
	Env.TestBuild(TEXT("Replacement"), Replaced, ECustomNavBuildStatus::Success, true);
	const TArray<FCustomNavBuildToken> Bakes = Gate.GetBakes();
	const int32 FirstQueuedBake = FCustomNavTileTestEnv::NumTiles;
	return TestTrue(TEXT("The waiting region bakes before the replacement"),
		Bakes.IsValidIndex(FirstQueuedBake) && Bakes[FirstQueuedBake].Key == WaitingKey);
}

#endif
