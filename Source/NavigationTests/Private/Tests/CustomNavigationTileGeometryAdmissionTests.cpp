// Created by Stalker7274

#include "Data/Struct/CustomNavigationTileState.h"
#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTileScene.h"
#include "Tests/CustomNavigationTileGeometryTestScene.h"
#include "Misc/AutomationTest.h"
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS
// ---------------------------------------------------------------------------------------------------------------------
// A tile loaded before its input waits, names what is missing and is published by itself once the last input arrives
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileGeometryArrivalTest, "CustomNavigation.TileGeometry.Arrival", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavTileGeometryArrivalTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("Arrival"));
	const uint64 Undeclared = FCustomNavTileGeometryTestScene::Undeclared;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(FCustomNavTileGeometryTestScene::MakeRegion(Key)))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FCustomNavTileKey Middle =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::Middle);
	// A resident tile with its own geometry, which the declarations do not concern.
	const FCustomNavTileKey East =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::East);
	const uint64 EastGeneration = Env.LoadTile(FCustomNavRuntimeTileScene::MakeLoad(East,
		FCustomNavRuntimeTileScene::FirstInput, FCustomNavTileGeometryTestScene::MakeFloor(East, Undeclared).Geometry));
	const FCustomNavSubmitResult Load = Runtime.SubmitTileLoad(FCustomNavTileGeometryTestScene::MakeLoad(West));
	const FCustomNavTileCompletion Early =
		Env.WaitForTile(TEXT("Early load"), Env.TestAccepted(TEXT("Early load"), Load));
	Env.TestTile(TEXT("Early load"), Early, ECustomNavBuildStatus::MissingInput);
	TestEqual(TEXT("Every missing coordinate has its error"), Early.Diagnostics.ErrorCount, 2);
	FCustomNavTileGeometryTestScene::TestMissing(*this, Runtime, West, {West.Coord, Middle.Coord});
	const FCustomNavRegionMeshPtr Others = Runtime.GetCurrentMesh(Key);

	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("First input"),
		FCustomNavTileGeometryTestScene::MakeFloor(West, Undeclared), ECustomNavBuildStatus::Success);
	TestTrue(TEXT("Input of a tile that still waits keeps the mesh of the others"),
		Others.IsValid() && Runtime.GetCurrentMesh(Key) == Others);
	FCustomNavTileGeometryTestScene::TestMissing(*this, Runtime, West, {Middle.Coord});
	FCustomNavTileGeometryTestScene::TestState(
		*this, Runtime, West, ECustomNavTileQueryState::Pending, ECustomNavTileGeometryState::Available);
	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Last input"),
		FCustomNavTileGeometryTestScene::MakeFloor(Middle, Undeclared), ECustomNavBuildStatus::Success);
	FCustomNavTileGeometryTestScene::TestState(
		*this, Runtime, West, ECustomNavTileQueryState::ResidentMesh, ECustomNavTileGeometryState::Available);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("The tile keeps the generation of its load"),
		Mesh.IsValid() && Mesh->Tiles.Num() == 2 && Mesh->Tiles[0].Generation == Load.Generation);
	Env.TestTile(TEXT("Unload the east"), Env.UnloadTile(FCustomNavRuntimeTileScene::MakeUnload(East, EastGeneration)),
		ECustomNavBuildStatus::Success);

	// Only the middle's floor in the padding is left, and none of it is walkable inside the tile.
	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Empty the west"),
		FCustomNavTileGeometryTestScene::MakeEmpty(
			West, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West)),
		ECustomNavBuildStatus::NoWalkableSurface);
	// Zero triangles are a valid input: the tile is resident without a mesh.
	const uint64 MiddleRevision = FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, Middle);
	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Empty the middle"),
		FCustomNavTileGeometryTestScene::MakeEmpty(Middle, MiddleRevision), ECustomNavBuildStatus::NoGeometry);
	FCustomNavTileGeometryTestScene::TestState(
		*this, Runtime, West, ECustomNavTileQueryState::ResidentEmpty, ECustomNavTileGeometryState::ExplicitlyEmpty);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Requests with an old revision, malformed input or a wrong target are refused and change nothing
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileGeometryRefusalTest, "CustomNavigation.TileGeometry.Refusal", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavTileGeometryRefusalTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("Refusal"));
	const uint64 Undeclared = FCustomNavTileGeometryTestScene::Undeclared;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !FCustomNavTileGeometryTestScene::LoadPaddedWest(Env, Key))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	const uint64 Current = FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West);
	const FCustomNavTileKey Middle =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::Middle);
	const FCustomNavTileKey East =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::East);
	const uint64 BuildRequestsBefore = Runtime.GetStats().NumBuildRequests;

	FCustomNavTileGeometryRequest InvalidOperation = FCustomNavTileGeometryTestScene::MakeWithdrawal(West, Current);
	InvalidOperation.Operation = static_cast<ECustomNavTileGeometryOperation>(MAX_uint8);
	Env.TestRefused(
		TEXT("Unknown operation"), Runtime.SubmitTileGeometry(InvalidOperation), ECustomNavSubmitStatus::InvalidInput);
	FCustomNavTileLoadRequest InvalidLoad = FCustomNavTileGeometryTestScene::MakeLoad(Middle);
	InvalidLoad.Source = static_cast<ECustomNavTileInputSource>(MAX_uint8);
	Env.TestRefused(
		TEXT("Unknown load source"), Runtime.SubmitTileLoad(InvalidLoad), ECustomNavSubmitStatus::InvalidInput);
	FCustomNavTileState LoadedState;
	TestTrue(TEXT("West has a loaded state"), Runtime.GetTileState(West, LoadedState));
	FCustomNavTileUpdateRequest InvalidUpdate;
	InvalidUpdate.Key = West;
	InvalidUpdate.ExpectedGeneration = LoadedState.Generation;
	InvalidUpdate.Source = static_cast<ECustomNavTileInputSource>(MAX_uint8);
	Env.TestRefused(
		TEXT("Unknown update source"), Runtime.SubmitTileUpdate(InvalidUpdate), ECustomNavSubmitStatus::InvalidInput);

	FCustomNavTileGeometryRequest Orphan = FCustomNavTileGeometryTestScene::MakeFloor(East, Undeclared);
	const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> VertexOnly =
		MakeShared<FCustomNavGeometryChunk, ESPMode::ThreadSafe>();
	VertexOnly->Vertices.Add(
		FCustomNavResidencyTestScene::GetTileCenter(FCustomNavTileGeometryTestScene::GetOrigin(), East.Coord));
	Orphan.Geometry = {VertexOnly};
	Env.TestRefused(
		TEXT("Vertex-only declaration"), Runtime.SubmitTileGeometry(Orphan), ECustomNavSubmitStatus::InvalidInput);
	FCustomNavTileGeometryTestScene::TestState(
		*this, Runtime, East, ECustomNavTileQueryState::Unloaded, ECustomNavTileGeometryState::Missing);
	FCustomNavTileGeometryTestScene::TestState(
		*this, Runtime, Middle, ECustomNavTileQueryState::Unloaded, ECustomNavTileGeometryState::Available);
	TestEqual(TEXT("Vertex-only input does not establish a revision"),
		FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, East), Undeclared);

	Env.TestRefused(TEXT("Old revision"),
		Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(West, Undeclared)),
		ECustomNavSubmitStatus::StaleRevision);
	Env.TestRefused(TEXT("Withdrawal of an old revision"),
		Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeWithdrawal(West, Undeclared)),
		ECustomNavSubmitStatus::StaleRevision);

	FCustomNavTileGeometryRequest NoChunks = FCustomNavTileGeometryTestScene::MakeFloor(West, Current);
	const FCustomNavGeometryChunkPtr FloorChunk = NoChunks.Geometry[0];
	NoChunks.Geometry.Reset();
	Env.TestRefused(
		TEXT("Set without chunks"), Runtime.SubmitTileGeometry(NoChunks), ECustomNavSubmitStatus::InvalidInput);
	FCustomNavTileGeometryRequest NullChunk = FCustomNavTileGeometryTestScene::MakeFloor(West, Current);
	NullChunk.Geometry.Add(nullptr);
	Env.TestRefused(TEXT("Null chunk"), Runtime.SubmitTileGeometry(NullChunk), ECustomNavSubmitStatus::InvalidInput);
	FCustomNavTileGeometryRequest Hollow = FCustomNavTileGeometryTestScene::MakeFloor(West, Current);
	Hollow.Geometry = {MakeShared<FCustomNavGeometryChunk, ESPMode::ThreadSafe>()};
	Env.TestRefused(
		TEXT("Chunks without geometry"), Runtime.SubmitTileGeometry(Hollow), ECustomNavSubmitStatus::InvalidInput);
	const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Endless =
		MakeShared<FCustomNavGeometryChunk, ESPMode::ThreadSafe>(*FloorChunk);
	Endless->Vertices[0].X = std::numeric_limits<double>::quiet_NaN();
	Hollow.Geometry = {Endless};
	Env.TestRefused(
		TEXT("Geometry that is not finite"), Runtime.SubmitTileGeometry(Hollow), ECustomNavSubmitStatus::InvalidInput);
	FCustomNavTileGeometryRequest FullEmpty = FCustomNavTileGeometryTestScene::MakeFloor(West, Current);
	FullEmpty.Operation = ECustomNavTileGeometryOperation::DeclareEmpty;
	Env.TestRefused(
		TEXT("Empty with chunks"), Runtime.SubmitTileGeometry(FullEmpty), ECustomNavSubmitStatus::InvalidInput);

	FCustomNavTileKey Outside = West;
	Outside.Coord = FCustomNavResidencyTestScene::RowSize;
	Env.TestRefused(TEXT("Outside the grid"),
		Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(Outside, Undeclared)),
		ECustomNavSubmitStatus::InvalidInput);
	FCustomNavTileKey OtherFrame = West;
	++OtherFrame.CoordinateFrame;
	Env.TestRefused(TEXT("Another frame"),
		Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(OtherFrame, Current)),
		ECustomNavSubmitStatus::UnknownRegion);
	FCustomNavTileState State;
	TestFalse(TEXT("Another frame has no tile state"), Runtime.GetTileState(OtherFrame, State));

	FCustomNavTileLoadRequest Mixed = FCustomNavTileGeometryTestScene::MakeLoad(
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::Middle));
	Mixed.Geometry = FCustomNavTileGeometryTestScene::MakeFloor(Mixed.Key, Undeclared).Geometry;
	Env.TestRefused(
		TEXT("Registry load with its own chunks"), Runtime.SubmitTileLoad(Mixed), ECustomNavSubmitStatus::InvalidInput);

	TestTrue(TEXT("Refusals keep the published mesh"), Runtime.GetCurrentMesh(Key) == Mesh);
	TestEqual(TEXT("Refusals leave no outstanding requests"), static_cast<uint64>(Runtime.GetStats().NumBuildRequests),
		BuildRequestsBefore);
	TestEqual(TEXT("Refusals keep the input revision"),
		FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, West), Current);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A newer declaration supersedes one that waits; a cancelled request keeps what it declared
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileGeometryReplaceTest, "CustomNavigation.TileGeometry.Replace", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavTileGeometryReplaceTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("Replace"));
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
	Env.GetGate().HoldBake(Key, West.Coord);
	const FCustomNavSubmitResult First = Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeFloor(
		Middle, FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, Middle)));
	const FCustomNavRequestHandle FirstHandle = Env.TestAccepted(TEXT("First change"), First);
	TestTrue(TEXT("The dependent bake is held"), Env.GetGate().WaitForHeldBake());
	const FCustomNavSubmitResult Second =
		Runtime.SubmitTileGeometry(FCustomNavTileGeometryTestScene::MakeEmpty(Middle, First.InputRevision));
	const FCustomNavRequestHandle SecondHandle = Env.TestAccepted(TEXT("Second change"), Second);
	Env.TestTile(
		TEXT("First change"), Env.WaitForTile(TEXT("First change"), FirstHandle), ECustomNavBuildStatus::Superseded);
	TestTrue(TEXT("The second change is cancelled"), Runtime.Cancel(SecondHandle));
	Env.TestTile(
		TEXT("Second change"), Env.WaitForTile(TEXT("Second change"), SecondHandle), ECustomNavBuildStatus::Cancelled);
	TestEqual(TEXT("The cancelled request keeps its declaration"),
		FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, Middle), Second.InputRevision);

	// A duplicate load joins the build the cancelled change started.
	const FCustomNavRequestHandle Join =
		Env.TestAccepted(TEXT("Joining load"), Runtime.SubmitTileLoad(FCustomNavTileGeometryTestScene::MakeLoad(West)));
	Env.GetGate().ReleaseBakes();
	Env.TestTile(TEXT("Joining load"), Env.WaitForTile(TEXT("Joining load"), Join), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	const double SeamX =
		FCustomNavResidencyTestScene::GetSeamX(FCustomNavTileGeometryTestScene::GetOrigin(), West.Coord);
	TestTrue(TEXT("The mesh was built from the newest declaration"),
		Mesh.IsValid() && Mesh->MeshBounds.Max.X <= SeamX - FCustomNavTileTestEnv::CellSize);

	const uint64 Unchanged = FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Empty again"),
		FCustomNavTileGeometryTestScene::MakeEmpty(Middle, Second.InputRevision), ECustomNavBuildStatus::Success);
	TestEqual(TEXT("Declaring the same again keeps the revision"), Unchanged, Second.InputRevision);
	TestTrue(TEXT("Declaring the same again keeps the mesh"), Runtime.GetCurrentMesh(Key) == Mesh);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// An update moves a loaded tile from its own geometry to the declared one
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavTileGeometrySourceSwitchTest, "CustomNavigation.TileGeometry.SourceSwitch",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavTileGeometrySourceSwitchTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("SourceSwitch"));
	const uint64 Undeclared = FCustomNavTileGeometryTestScene::Undeclared;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(FCustomNavTileGeometryTestScene::MakeRegion(Key)))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FCustomNavTileKey Middle =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::Middle);
	const FCustomNavTileGeometryRequest WestFloor = FCustomNavTileGeometryTestScene::MakeFloor(West, Undeclared);
	const uint64 Generation = Env.LoadTile(
		FCustomNavRuntimeTileScene::MakeLoad(West, FCustomNavRuntimeTileScene::FirstInput, WestFloor.Geometry));
	const FCustomNavRegionMeshPtr Own = Runtime.GetCurrentMesh(Key);
	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Declare the west"), WestFloor, ECustomNavBuildStatus::Success);
	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Declare the middle"),
		FCustomNavTileGeometryTestScene::MakeFloor(Middle, Undeclared), ECustomNavBuildStatus::Success);
	TestTrue(TEXT("Declarations do not touch a tile with its own geometry"), Runtime.GetCurrentMesh(Key) == Own);
	Env.TestRefused(TEXT("Load with another source"),
		Runtime.SubmitTileLoad(FCustomNavTileGeometryTestScene::MakeLoad(West)), ECustomNavSubmitStatus::InvalidInput);

	FCustomNavTileUpdateRequest Switch;
	Switch.Key = West;
	Switch.ExpectedGeneration = Generation;
	Switch.Source = ECustomNavTileInputSource::Registry;
	const FCustomNavRequestHandle Handle = Env.TestAccepted(TEXT("Switch"), Runtime.SubmitTileUpdate(Switch));
	Env.TestTile(TEXT("Switch"), Env.WaitForTile(TEXT("Switch"), Handle), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Declared = Runtime.GetCurrentMesh(Key);
	TestTrue(TEXT("The tile now reads the neighbour's floor too"),
		Own.IsValid() && Declared.IsValid() && Declared->MeshBounds.Max.X > Own->MeshBounds.Max.X);
	return true;
}

#endif
