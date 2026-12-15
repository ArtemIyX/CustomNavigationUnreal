// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Geometry of unfinished builds stays within its budget, and finished builds give their share back
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeGeometryLimitTest, "CustomNavigation.Runtime.GeometryLimit", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeGeometryLimitTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey FirstKey(TEXT("First"));
	const FCustomNavRegionBuildRequest First = FCustomNavRuntimeTestScene::MakeFloorRegion(FirstKey, Center);
	const FCustomNavRegionBuildRequest Second =
		FCustomNavRuntimeTestScene::MakeFloorRegion(FCustomNavRegionKey(TEXT("Second")), Center);
	const FCustomNavRegionBuildRequest Third =
		FCustomNavRuntimeTestScene::MakeFloorRegion(FCustomNavRegionKey(TEXT("Third")), Center);
	int64 ChunkBytes = 0;
	for (const FCustomNavGeometryChunkPtr& Chunk : First.Geometry)
	{
		ChunkBytes += static_cast<int64>(Chunk->GetRetainedSize());
	}
	// Room for two floors and some bookkeeping, but not for three.
	FCustomNavRuntimeConfig Config;
	Config.MaxGeometryBytes = ChunkBytes * 5 / 2;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Env.GetGate().HoldBake(FirstKey, FIntPoint(0, 0));
	const FCustomNavRequestHandle FirstBuild = Env.TestAccepted(TEXT("First"), Runtime.SubmitRegion(First));
	TestTrue(TEXT("The first build is held"), Env.GetGate().WaitForHeldBake());
	const FCustomNavRequestHandle SecondBuild = Env.TestAccepted(TEXT("Second"), Runtime.SubmitRegion(Second));
	TestTrue(TEXT("The chunks are counted"), Runtime.GetStats().GeometryBytes >= ChunkBytes * 2);
	Env.TestRefused(TEXT("Third"), Runtime.SubmitRegion(Third), ECustomNavSubmitStatus::QueueFull);
	TestEqual(TEXT("A refused region does not exist"), Runtime.GetStats().NumRegions, 2);

	Env.GetGate().ReleaseBakes();
	const TArray<FCustomNavBuildCompletion> Completions =
		Env.WaitForBuilds(TEXT("First two"), {FirstBuild, SecondBuild});
	TestEqual(TEXT("Both builds ended"), Completions.Num(), 2);
	Env.TestNothingHeld(TEXT("After two builds"));
	TestTrue(TEXT("The third region fits now"), Env.BuildRegion(Third).IsValid());

	FCustomNavRegionBuildRequest Huge = First;
	Huge.Geometry.Append(Second.Geometry);
	Huge.Geometry.Append(Third.Geometry);
	const FCustomNavSubmitResult TooLarge = Runtime.SubmitRegion(Huge);
	Env.TestRefused(TEXT("Larger than the budget"), TooLarge, ECustomNavSubmitStatus::InvalidInput);
	TestTrue(TEXT("Larger than the budget: says so"),
		TooLarge.Diagnostics.Contains(ECustomNavDiagnosticCode::SubmissionTooLarge));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The number of regions is limited, and a removed region makes room
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeRegionLimitTest, "CustomNavigation.Runtime.RegionLimit", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeRegionLimitTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey FirstKey(TEXT("First"));
	const FCustomNavRegionBuildRequest First = FCustomNavRuntimeTestScene::MakeFloorRegion(FirstKey, Center);
	const FCustomNavRegionBuildRequest Second =
		FCustomNavRuntimeTestScene::MakeFloorRegion(FCustomNavRegionKey(TEXT("Second")), Center);
	FCustomNavRuntimeConfig Config;
	Config.MaxRegions = 1;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	TestTrue(TEXT("The first region fits"), Env.BuildRegion(First).IsValid());
	Env.TestRefused(TEXT("Second"), Runtime.SubmitRegion(Second), ECustomNavSubmitStatus::QueueFull);
	TestTrue(TEXT("An existing region can be replaced"), Env.BuildRegion(First).IsValid());
	TestTrue(TEXT("The first region is removed"), Runtime.RemoveRegion(FirstKey));
	TestTrue(TEXT("The second region fits now"), Env.BuildRegion(Second).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeNoOpBudgetTest, "CustomNavigation.Runtime.NoOpBudget", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeNoOpBudgetTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey StableKey(TEXT("NoOpBudgetStable"));
	const FCustomNavRegionKey BusyKey(TEXT("NoOpBudgetBusy"));
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionBuildRequest Stable = FCustomNavRuntimeTestScene::MakeFloorRegion(StableKey, Center);
	FCustomNavRegionBuildRequest Busy = Stable;
	Busy.Region.Key = BusyKey;
	FCustomNavRuntimeConfig Config;
	Config.MaxGeometryBytes = 0;
	for (const FCustomNavGeometryChunkPtr& Chunk : Busy.Geometry)
	{
		Config.MaxGeometryBytes += static_cast<int64>(Chunk->GetRetainedSize()) + sizeof(FCustomNavGeometryChunkPtr);
	}
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config))
	{
		return false;
	}
	const FCustomNavRegionMeshPtr StableMesh = Env.BuildRegion(Stable);
	if (!StableMesh.IsValid())
	{
		return false;
	}

	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Env.GetGate().HoldBake(BusyKey, FIntPoint::ZeroValue);
	const FCustomNavRequestHandle BusyBuild = Env.TestAccepted(TEXT("Busy region"), Runtime.SubmitRegion(Busy));
	if (!TestTrue(TEXT("Busy region holds the geometry budget"), Env.GetGate().WaitForHeldBake()))
	{
		return false;
	}
	TestEqual(TEXT("The full budget is reserved"), Runtime.GetStats().GeometryBytes, Config.MaxGeometryBytes);
	const int32 PreparedBefore = Env.GetGate().GetNumPreparedGeometry();
	FCustomNavRegionBuildRequest Another = Stable;
	Another.Region.Key = FCustomNavRegionKey(TEXT("BudgetOverflow"));
	Env.TestRefused(TEXT("A full region cannot prepare geometry"), Runtime.SubmitRegion(Another),
		ECustomNavSubmitStatus::QueueFull);
	const FBox InRegion = FCustomNavRuntimeTestScene::MakeRouteObstacle(Center);
	Env.TestRefused(TEXT("A dirty update cannot prepare geometry"),
		Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(StableKey, Stable.Geometry, InRegion)),
		ECustomNavSubmitStatus::QueueFull);
	TestEqual(
		TEXT("Rejected submissions skip the chunk array copy"), Env.GetGate().GetNumPreparedGeometry(), PreparedBefore);
	const FVector FarAway = Center + FVector(FCustomNavTileTestEnv::TileSize * 3.0, 0.0, 0.0);
	const FBox Outside = FCustomNavRuntimeTestScene::MakeObstacleBounds(FarAway);
	const FCustomNavRequestHandle NoOp = Env.TestAccepted(TEXT("No-op while geometry budget is full"),
		Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(StableKey, Stable.Geometry, Outside)));
	Env.TestBuild(TEXT("The update completes without baking"), Env.WaitForBuild(TEXT("No-op"), NoOp),
		ECustomNavBuildStatus::Success, true);
	TestTrue(TEXT("The stable mesh is preserved"), Runtime.GetCurrentMesh(StableKey) == StableMesh);
	TestEqual(TEXT("The no-op skips the chunk array copy"), Env.GetGate().GetNumPreparedGeometry(), PreparedBefore);
	Env.GetGate().ReleaseBakes();
	Env.TestBuild(
		TEXT("Busy region"), Env.WaitForBuild(TEXT("Busy region"), BusyBuild), ECustomNavBuildStatus::Success, true);
	return true;
}

#endif
