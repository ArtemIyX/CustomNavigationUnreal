// Created by Stalker7274

#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Tests/CustomNavigationRuntimeTileScene.h"
#include "Tests/CustomNavigationSpatialTestClient.h"
#include "Tests/CustomNavigationSpatialTestScene.h"
#include "Tests/CustomNavigationTileGeometryTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
// ---------------------------------------------------------------------------------------------------------------------
// Declared geometry of an unloaded neighbour pads the seam like full input would, without being queryable
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavTileGeometrySeamlessPlaneTest, "CustomNavigation.TileGeometry.SeamlessPlane",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavTileGeometrySeamlessPlaneTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Padded(TEXT("Padded"));
	const FCustomNavRegionKey Reference(TEXT("Reference"));
	const FVector Origin = FCustomNavTileGeometryTestScene::GetOrigin();
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Padded)
		|| !Env.SetUpStreaming(FCustomNavTileGeometryTestScene::MakeRegion(Reference)))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Padded, FCustomNavResidencyTestScene::West);
	const FCustomNavTileKey Middle =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Padded, FCustomNavResidencyTestScene::Middle);
	const double SeamX = FCustomNavResidencyTestScene::GetSeamX(Origin, West.Coord);
	const int64 PaddedCacheBytes = Runtime.GetStats().TileCacheBytes;
	// The reference tile brings the whole plane as its own input.
	FCustomNavRuntimeTileScene::FGeometry FullInput =
		FCustomNavResidencyTestScene::MakeFloor(Origin, West.Coord).Geometry;
	FullInput.Append(FCustomNavResidencyTestScene::MakeFloor(Origin, Middle.Coord).Geometry);
	const FCustomNavTileLoadRequest FullLoad =
		FCustomNavRuntimeTileScene::MakeLoad(FCustomNavTileGeometryTestScene::MakeKey(Runtime, Reference, West.Coord),
			FCustomNavRuntimeTileScene::FirstInput, FullInput);
	TestTrue(TEXT("The reference tile is loaded"), Env.LoadTile(FullLoad) != 0);
	const int64 ReferenceCacheBytes = Runtime.GetStats().TileCacheBytes - PaddedCacheBytes;
	TestTrue(TEXT("The registry tile cache charges its contributor metadata"), PaddedCacheBytes > ReferenceCacheBytes);

	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Padded);
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("Padded"), Mesh, {West.Coord});
	FCustomNavResidencyTestScene::TestSameMesh(
		*this, TEXT("Padded against full input"), Mesh, Runtime.GetCurrentMesh(Reference));
	if (!Mesh.IsValid())
	{
		return false;
	}
	TestTrue(TEXT("The unloaded neighbour's floor keeps the tile walkable up to the seam"),
		Mesh->MeshBounds.Max.X >= SeamX - FCustomNavTileTestEnv::CoreTolerance);
	const TArray<FCustomNavTileContributor>& Contributors = Mesh->Tiles[0].InputContributors;
	TestTrue(TEXT("The mesh names both contributing coordinates and their revisions"),
		Contributors.Num() == 2 && Contributors[0].Coord == West.Coord && Contributors[1].Coord == Middle.Coord
			&& Contributors[0].InputRevision == FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West)
			&& Contributors[1].InputRevision == FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, Middle));

	FCustomNavTileGeometryTestScene::TestState(
		*this, Runtime, Middle, ECustomNavTileQueryState::Unloaded, ECustomNavTileGeometryState::Available);
	const FCustomNavSpatialTestClient Client(*this, Runtime);
	const FCustomNavProjectionResult OnMiddle =
		Client.Project(TEXT("On the padding"), FCustomNavSpatialTestScene::MakeProjection(Padded,
												   FCustomNavResidencyTestScene::GetTileCenter(Origin, Middle.Coord)));
	TestNotEqual(TEXT("The padding is not queryable"), OnMiddle.Status, ECustomNavQueryStatus::Success);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// An explicitly empty neighbour gives a defined bake; a withdrawn one leaves the tile pending as MissingInput
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavTileGeometryEmptyVersusMissingTest,
	"CustomNavigation.TileGeometry.EmptyVersusMissing", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavTileGeometryEmptyVersusMissingTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("EmptyVersusMissing"));
	const FVector Origin = FCustomNavTileGeometryTestScene::GetOrigin();
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FCustomNavTileKey Middle =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::Middle);
	const double SeamX = FCustomNavResidencyTestScene::GetSeamX(Origin, West.Coord);
	const uint64 Floor = FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, Middle);
	const uint64 Empty = FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Declare the middle empty"),
		FCustomNavTileGeometryTestScene::MakeEmpty(Middle, Floor), ECustomNavBuildStatus::Success);
	TestTrue(TEXT("The input revision grows"), Empty > Floor);
	FCustomNavTileGeometryTestScene::TestState(
		*this, Runtime, West, ECustomNavTileQueryState::ResidentMesh, ECustomNavTileGeometryState::Available);
	FCustomNavTileGeometryTestScene::TestState(
		*this, Runtime, Middle, ECustomNavTileQueryState::Unloaded, ECustomNavTileGeometryState::ExplicitlyEmpty);
	const FCustomNavRegionMeshPtr Eroded = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("Declared emptiness erodes the tile at the seam"),
		Eroded.IsValid() && Eroded->MeshBounds.Max.X <= SeamX - FCustomNavTileTestEnv::CellSize);

	const uint64 Withdrawn = FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Withdraw the middle"),
		FCustomNavTileGeometryTestScene::MakeWithdrawal(Middle, Empty), ECustomNavBuildStatus::NoGeometry);
	TestTrue(TEXT("A withdrawal is a new input revision too"), Withdrawn > Empty);
	FCustomNavTileGeometryTestScene::TestState(
		*this, Runtime, West, ECustomNavTileQueryState::Pending, ECustomNavTileGeometryState::Available);
	FCustomNavTileGeometryTestScene::TestState(
		*this, Runtime, Middle, ECustomNavTileQueryState::Unloaded, ECustomNavTileGeometryState::Missing);
	FCustomNavTileGeometryTestScene::TestMissing(*this, Runtime, West, {Middle.Coord});

	const FCustomNavSubmitResult Retry = Runtime.SubmitTileLoad(FCustomNavTileGeometryTestScene::MakeLoad(West));
	const FCustomNavTileCompletion Missing =
		Env.WaitForTile(TEXT("Load with missing input"), Env.TestAccepted(TEXT("Load with missing input"), Retry));
	Env.TestTile(TEXT("Load with missing input"), Missing, ECustomNavBuildStatus::MissingInput);
	TestTrue(TEXT("The result says why"), Missing.Diagnostics.Contains(ECustomNavDiagnosticCode::TileInputMissing));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Unloading a tile keeps its geometry as padding of its neighbours
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileGeometryUnloadTest, "CustomNavigation.TileGeometry.Unload", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavTileGeometryUnloadTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("Unload"));
	const FVector Origin = FCustomNavTileGeometryTestScene::GetOrigin();
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FCustomNavTileKey Middle =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::Middle);
	const FCustomNavTileKey East =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::East);
	const FCustomNavRegionMeshPtr WestAlone = Runtime.GetCurrentMesh(Key);
	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Declare the east empty"),
		FCustomNavTileGeometryTestScene::MakeEmpty(East, FCustomNavTileGeometryTestScene::Undeclared),
		ECustomNavBuildStatus::Success);
	TestTrue(TEXT("Input the tile does not read keeps the mesh"), Runtime.GetCurrentMesh(Key) == WestAlone);

	const uint64 Generation = Env.LoadTile(FCustomNavTileGeometryTestScene::MakeLoad(Middle));
	const FCustomNavSpatialTestClient Client(*this, Runtime);
	const FCustomNavProjectionRequest OnMiddle = FCustomNavSpatialTestScene::MakeProjection(
		Key, FCustomNavResidencyTestScene::GetTileCenter(Origin, Middle.Coord));
	TestEqual(TEXT("The loaded middle is queryable"), Client.Project(TEXT("Loaded middle"), OnMiddle).Status,
		ECustomNavQueryStatus::Success);

	Env.TestTile(TEXT("Unload the middle"), Env.UnloadTile(FCustomNavRuntimeTileScene::MakeUnload(Middle, Generation)),
		ECustomNavBuildStatus::Success);
	FCustomNavTileGeometryTestScene::TestState(
		*this, Runtime, Middle, ECustomNavTileQueryState::Unloaded, ECustomNavTileGeometryState::Available);
	TestNotEqual(TEXT("The unloaded middle is not queryable"), Client.Project(TEXT("Unloaded middle"), OnMiddle).Status,
		ECustomNavQueryStatus::Success);

	// New geometry of the same shape makes the west bake again, now beside an unloaded tile.
	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Declare the west again"),
		FCustomNavTileGeometryTestScene::MakeFloor(
			West, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West)),
		ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Rebuilt = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("The west was baked again"), Rebuilt.IsValid() && Rebuilt->NumRebuiltTiles() == 1);
	FCustomNavResidencyTestScene::TestSameMesh(*this, TEXT("Padding after the unload"), Rebuilt, WestAlone);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Declared geometry outlives the caller's references, and is freed after its withdrawal
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileGeometryWithdrawTest, "CustomNavigation.TileGeometry.Withdraw", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavTileGeometryWithdrawTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("Withdraw"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FCustomNavTileKey Middle =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::Middle);
	FCustomNavTileGeometryRequest Floor = FCustomNavTileGeometryTestScene::MakeFloor(
		Middle, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, Middle));
	const TWeakPtr<const FCustomNavGeometryChunk, ESPMode::ThreadSafe> Input = Floor.Geometry[0];
	const uint64 Declared = FCustomNavTileGeometryTestScene::Apply(
		Env, TEXT("Declare the middle again"), Floor, ECustomNavBuildStatus::Success);
	Floor.Geometry.Reset();
	TestTrue(TEXT("The registry keeps input the caller dropped"), Input.IsValid());

	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Withdraw the middle"),
		FCustomNavTileGeometryTestScene::MakeWithdrawal(Middle, Declared), ECustomNavBuildStatus::NoGeometry);
	TestFalse(TEXT("The dependent tile is no longer published"), Runtime.GetCurrentMesh(Key).IsValid());
	FCustomNavTileGeometryTestScene::TestState(
		*this, Runtime, West, ECustomNavTileQueryState::Pending, ECustomNavTileGeometryState::Available);

	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Withdraw the west"),
		FCustomNavTileGeometryTestScene::MakeWithdrawal(
			West, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West)),
		ECustomNavBuildStatus::Success);
	TestTrue(TEXT("Withdrawn input is given back"), Env.WaitForGeometryRelease(TEXT("Withdrawn input")));
	TestFalse(TEXT("The withdrawn chunk is freed"), Input.IsValid());
	TestTrue(TEXT("Region removed"), Runtime.RemoveRegion(Key));
	Env.TestNothingHeld(TEXT("After the region was removed"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A withdrawal during a bake that reads the input ends the bake, and the input is freed once the builder lets go
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavTileGeometryWithdrawDuringBakeTest,
	"CustomNavigation.TileGeometry.WithdrawDuringBake", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavTileGeometryWithdrawDuringBakeTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("WithdrawDuringBake"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FCustomNavTileKey Middle =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::Middle);
	FCustomNavTileGeometryRequest Floor = FCustomNavTileGeometryTestScene::MakeFloor(
		Middle, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, Middle));
	const TWeakPtr<const FCustomNavGeometryChunk, ESPMode::ThreadSafe> Input = Floor.Geometry[0];
	Env.GetGate().HoldBake(Key, West.Coord);
	const FCustomNavSubmitResult Change = Runtime.SubmitTileGeometry(Floor);
	const FCustomNavRequestHandle ChangeHandle = Env.TestAccepted(TEXT("Change"), Change);
	Floor.Geometry.Reset();
	TestTrue(TEXT("The bake that reads the input is held"), Env.GetGate().WaitForHeldBake());

	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Withdraw the middle"),
		FCustomNavTileGeometryTestScene::MakeWithdrawal(Middle, Change.InputRevision),
		ECustomNavBuildStatus::NoGeometry);
	Env.TestTile(TEXT("Change"), Env.WaitForTile(TEXT("Change"), ChangeHandle), ECustomNavBuildStatus::Superseded);
	TestFalse(TEXT("The cancelled bake published nothing"), Runtime.GetCurrentMesh(Key).IsValid());
	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Withdraw the west"),
		FCustomNavTileGeometryTestScene::MakeWithdrawal(
			West, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West)),
		ECustomNavBuildStatus::Success);
	TestTrue(TEXT("Withdrawn input is given back"), Env.WaitForGeometryRelease(TEXT("Withdrawn input")));
	TestFalse(TEXT("The withdrawn chunk is freed"), Input.IsValid());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Geometry that reaches beyond the neighbours of its coordinate is part of every tile it reaches
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileGeometryOverhangTest, "CustomNavigation.TileGeometry.Overhang", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavTileGeometryOverhangTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("Overhang"));
	const FVector Origin = FCustomNavTileGeometryTestScene::GetOrigin();
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FCustomNavTileKey East =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::East);
	const FCustomNavRegionMeshPtr Clear = Runtime.GetCurrentMesh(Key);
	FCustomNavTileGeometryRequest Obstacle =
		FCustomNavTileGeometryTestScene::MakeFloor(East, FCustomNavTileGeometryTestScene::Undeclared);
	Obstacle.Geometry = {FCustomNavRuntimeTestScene::MakeBox(FCustomNavRuntimeTestScene::MakeObstacleBounds(
		FCustomNavResidencyTestScene::GetTileCenter(Origin, West.Coord)))};
	const uint64 Declared = FCustomNavTileGeometryTestScene::Apply(
		Env, TEXT("Declare an obstacle far away"), Obstacle, ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Blocked = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("The obstacle is baked into the tile it reaches"),
		Clear.IsValid() && Blocked.IsValid() && Blocked->PolyVertices != Clear->PolyVertices);
	TestTrue(TEXT("The far coordinate is named as a contributor"),
		Blocked.IsValid() && Blocked->Tiles[0].InputContributors.Num() == FCustomNavResidencyTestScene::RowTiles);

	// The far coordinate is no required input, so the tile stays resident without it.
	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Withdraw the obstacle"),
		FCustomNavTileGeometryTestScene::MakeWithdrawal(East, Declared), ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::TestSameMesh(*this, TEXT("After the withdrawal"), Runtime.GetCurrentMesh(Key), Clear);
	return true;
}

#endif
