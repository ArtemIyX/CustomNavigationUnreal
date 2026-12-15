// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A runtime without room for anything is not created
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeConfigTest, "CustomNavigation.Runtime.Config", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeConfigTest::RunTest(const FString& Parameters)
{
	FCustomNavRuntimeConfig NoPaths;
	NoPaths.MaxPathRequests = 0;
	FCustomNavRuntimeConfig NoPathMemory;
	NoPathMemory.MaxPathResultBytes = 0;
	FCustomNavRuntimeConfig NoBuilds;
	NoBuilds.MaxBuildRequests = -1;
	FCustomNavRuntimeConfig NoGeometry;
	NoGeometry.MaxGeometryBytes = 0;
	FCustomNavRuntimeConfig NoRegions;
	NoRegions.MaxRegions = 0;
	for (const FCustomNavRuntimeConfig& Config : {NoPaths, NoPathMemory, NoBuilds, NoGeometry, NoRegions})
	{
		TestFalse(TEXT("A limit that is not positive is refused"), FCustomNavRuntime::Create(Config).IsValid());
	}
	const FCustomNavRuntimeConfig Defaults;
	TestEqual(TEXT("Four query workers by default"), Defaults.NumQueryWorkers, 4);
	TestTrue(TEXT("The defaults work"), FCustomNavRuntime::Create(Defaults).IsValid());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Malformed region submissions are refused at once and leave no trace
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeInvalidRegionTest, "CustomNavigation.Runtime.InvalidRegion", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeInvalidRegionTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionBuildRequest Region =
		FCustomNavRuntimeTestScene::MakeFloorRegion(FCustomNavRegionKey(TEXT("InvalidRegion")), FVector::ZeroVector);
	constexpr ECustomNavSubmitStatus InvalidInput = ECustomNavSubmitStatus::InvalidInput;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();

	FCustomNavRegionBuildRequest NoId = Region;
	NoId.Region.Key = FCustomNavRegionKey();
	Env.TestRefused(TEXT("No region id"), Runtime.SubmitRegion(NoId), InvalidInput);
	FCustomNavRegionBuildRequest NullChunk = Region;
	NullChunk.Geometry.Add(nullptr);
	Env.TestRefused(TEXT("Null chunk"), Runtime.SubmitRegion(NullChunk), InvalidInput);
	FCustomNavRegionBuildRequest NoCells = Region;
	NoCells.Region.Settings.CellSize = -1.f;
	Env.TestRefused(TEXT("Negative cell size"), Runtime.SubmitRegion(NoCells), InvalidInput);
	FCustomNavRegionBuildRequest NoGrid = Region;
	NoGrid.Region.WorldBounds.Max.X += FCustomNavTileTestEnv::CellSize;
	const FCustomNavSubmitResult GridResult = Runtime.SubmitRegion(NoGrid);
	Env.TestRefused(TEXT("Bounds without a whole number of tiles"), GridResult, InvalidInput);
	TestTrue(TEXT("The refusal says why"), GridResult.Diagnostics.Contains(ECustomNavDiagnosticCode::InvalidTileGrid));

	TestEqual(TEXT("No region was created"), Runtime.GetStats().NumRegions, 0);
	Env.TestNothingHeld(TEXT("After refused regions"));

	const FCustomNavRegionMeshPtr Mesh = Env.BuildRegion(Region);
	if (!Mesh.IsValid())
	{
		return false;
	}
	constexpr double TooManyHeightCells = 8192.0;
	FCustomNavRegionBuildRequest TooTall = Region;
	TooTall.Region.WorldBounds.Max.Z =
		TooTall.Region.WorldBounds.Min.Z + TooManyHeightCells * TooTall.Region.Settings.CellHeight;
	const FCustomNavSubmitResult HeightResult = Runtime.SubmitRegion(TooTall);
	Env.TestRefused(TEXT("Raster height exceeds the packed span range"), HeightResult, InvalidInput);
	TestTrue(TEXT("The refusal identifies the height limit"),
		HeightResult.Diagnostics.Contains(ECustomNavDiagnosticCode::GridTooLarge));
	TestTrue(TEXT("The previous mesh stays published"), Runtime.GetCurrentMesh(Region.Region.Key) == Mesh);
	Env.TestNothingHeld(TEXT("After refused replacement"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Malformed updates and updates of a region that does not exist are refused at once
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeInvalidUpdateTest, "CustomNavigation.Runtime.InvalidUpdate", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeInvalidUpdateTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionUpdateRequest Update = FCustomNavRuntimeTestScene::MakeUpdate(
		FCustomNavRegionKey(TEXT("InvalidUpdate")), FCustomNavRuntimeTestScene::MakeFloor(FVector::ZeroVector),
		FCustomNavRuntimeTestScene::MakeRouteObstacle(FVector::ZeroVector));
	constexpr ECustomNavSubmitStatus InvalidInput = ECustomNavSubmitStatus::InvalidInput;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();

	FCustomNavRegionUpdateRequest NoBounds = Update;
	NoBounds.DirtyBounds.Empty();
	Env.TestRefused(TEXT("No dirty bounds"), Runtime.SubmitUpdate(NoBounds), InvalidInput);
	FCustomNavRegionUpdateRequest UnsetBounds = Update;
	UnsetBounds.DirtyBounds.Add(FBox(ForceInit));
	Env.TestRefused(TEXT("Unset dirty bounds"), Runtime.SubmitUpdate(UnsetBounds), InvalidInput);
	FCustomNavRegionUpdateRequest InvertedBounds = Update;
	Swap(InvertedBounds.DirtyBounds[0].Min.Y, InvertedBounds.DirtyBounds[0].Max.Y);
	Env.TestRefused(TEXT("Inverted dirty bounds"), Runtime.SubmitUpdate(InvertedBounds), InvalidInput);
	FCustomNavRegionUpdateRequest FlatBounds = Update;
	FlatBounds.DirtyBounds[0].Max.Z = FlatBounds.DirtyBounds[0].Min.Z;
	Env.TestRefused(TEXT("Flat dirty bounds are valid, only the region is unknown"), Runtime.SubmitUpdate(FlatBounds),
		ECustomNavSubmitStatus::UnknownRegion);
	FCustomNavRegionUpdateRequest NullChunk = Update;
	NullChunk.Geometry.Add(nullptr);
	Env.TestRefused(TEXT("Null chunk"), Runtime.SubmitUpdate(NullChunk), InvalidInput);
	Env.TestRefused(TEXT("Unknown region"), Runtime.SubmitUpdate(Update), ECustomNavSubmitStatus::UnknownRegion);
	Env.TestNothingHeld(TEXT("After refused updates"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Malformed queries are refused at once; a query without a region is answered like one without a mesh
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeInvalidPathTest, "CustomNavigation.Runtime.InvalidPath", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeInvalidPathTest::RunTest(const FString& Parameters)
{
	const FCustomNavPathSubmission Path =
		FCustomNavRuntimeTestScene::MakeCrossTilePath(FCustomNavRegionKey(TEXT("InvalidPath")), FVector::ZeroVector);
	constexpr ECustomNavSubmitStatus InvalidInput = ECustomNavSubmitStatus::InvalidInput;
	FCustomNavRuntimeConfig Config;
	Config.MaxPathResultBytes = 16 * 1024;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();

	FCustomNavPathSubmission NoRegionId = Path;
	NoRegionId.Request.Key = FCustomNavRegionKey();
	Env.TestRefused(TEXT("No region id"), Runtime.SubmitPath(NoRegionId), InvalidInput);
	FCustomNavPathSubmission NoLimit = Path;
	NoLimit.Request.Limits.MaxWaypoints = 0;
	Env.TestRefused(TEXT("No waypoints allowed"), Runtime.SubmitPath(NoLimit), InvalidInput);
	FCustomNavPathSubmission TooLong = Path;
	TooLong.Request.Limits.MaxWaypoints = FCustomNavPathLimits::MaxBufferEntries;
	Env.TestRefused(TEXT("A route that can never fit"), Runtime.SubmitPath(TooLong), InvalidInput);
	Env.TestNothingHeld(TEXT("After refused queries"));

	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Unknown region"), Env.FindPath(TEXT("Unknown region"), Path),
		ECustomNavPathStatus::MeshUnavailable);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Handles of the other kind and stale handles are dropped; an update outside the region changes nothing
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeNoEffectTest, "CustomNavigation.Runtime.NoEffect", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeNoEffectTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("NoEffect"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	const FCustomNavRegionMeshPtr Mesh = Env.BuildRegion(Region);
	if (!Mesh.IsValid())
	{
		return false;
	}
	const int32 NumBakes = Env.GetGate().GetBakes().Num();
	const FBox FarBox = FCustomNavRuntimeTestScene::MakeObstacleBounds(
		Center + FVector(FCustomNavTileTestEnv::TileSize * 3.0, 0.0, 0.0));
	const FCustomNavRequestHandle Update = Env.TestAccepted(
		TEXT("Far update"), Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, FarBox)));
	TArray<FCustomNavRequestHandle> Handles = {Update};
	TArray<FCustomNavPathCompletion> Paths;
	Runtime.CollectPaths(Handles, Paths);
	TestTrue(TEXT("A build handle names no path"), Handles.IsEmpty() && Paths.IsEmpty());

	const FCustomNavRequestHandle OtherUpdate = Env.TestAccepted(TEXT("Another far update"),
		Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, FarBox)));
	const TArray<FCustomNavBuildCompletion> Completions = Env.WaitForBuilds(TEXT("Far updates"), {Update, OtherUpdate});
	TestEqual(TEXT("Both updates completed"), Completions.Num(), 2);
	for (const FCustomNavBuildCompletion& Completion : Completions)
	{
		Env.TestBuild(TEXT("Far update"), Completion, ECustomNavBuildStatus::Success, true);
		TestEqual(TEXT("The revision stays"), Completion.Revision, Mesh->Revision);
	}
	TestTrue(TEXT("The mesh stays"), Runtime.GetCurrentMesh(Key) == Mesh);
	TestEqual(TEXT("No tile was baked"), Env.GetGate().GetBakes().Num(), NumBakes);
	TestFalse(TEXT("A collected request cannot be cancelled"), Runtime.Cancel(Update));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeClosedAdmissionTest, "CustomNavigation.Runtime.ClosedAdmission", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeClosedAdmissionTest::RunTest(const FString& Parameters)
{
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Runtime.Shutdown();

	constexpr ECustomNavSubmitStatus ShutDown = ECustomNavSubmitStatus::ShutDown;
	Env.TestRefused(TEXT("Missing region key"), Runtime.SubmitRegion(FCustomNavRegionBuildRequest()), ShutDown);
	Env.TestRefused(TEXT("Missing dirty bounds"), Runtime.SubmitUpdate(FCustomNavRegionUpdateRequest()), ShutDown);
	Env.TestRefused(TEXT("Missing path key"), Runtime.SubmitPath(FCustomNavPathSubmission()), ShutDown);
	Env.TestNothingHeld(TEXT("After refused submissions"));
	return true;
}

#endif
