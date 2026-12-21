// Created by Stalker7274

#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Tests/CustomNavigationSpatialTestClient.h"
#include "Tests/CustomNavigationSpatialTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Malformed residency requests are refused before they change anything
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencyValidationTest, "CustomNavigation.Residency.Validation", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencyValidationTest::RunTest(const FString& Parameters)
{
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FIntPoint OutsideX(FCustomNavResidencyTestScene::RowTiles, 0);
	const FIntPoint OutsideY(0, 1);
	const FIntPoint Negative(-1, 0);
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("Validation"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	static_cast<void>(
		Env.BuildRegion(FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyTestScene::RowSize)));

	const FCustomNavSubmitResult PastX =
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {OutsideX}));
	Env.TestRefused(TEXT("Load past the grid"), PastX, ECustomNavSubmitStatus::InvalidInput);
	TestTrue(TEXT("Load past the grid: names the coordinate"),
		PastX.Diagnostics.Contains(ECustomNavDiagnosticCode::InvalidTileCoordinate));
	Env.TestRefused(TEXT("Input past the grid"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {OutsideY}, {})),
		ECustomNavSubmitStatus::InvalidInput);
	Env.TestRefused(TEXT("Unload before the grid"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeUnload(Key, {Negative})),
		ECustomNavSubmitStatus::InvalidInput);

	Env.TestRefused(TEXT("Input set twice"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West, West}, {})),
		ECustomNavSubmitStatus::InvalidInput);
	FCustomNavTileResidencyRequest SetAndRemove = FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West}, {});
	SetAndRemove.RemoveGeometry.Add(West);
	Env.TestRefused(
		TEXT("Input set and removed"), Runtime.SubmitTileResidency(SetAndRemove), ECustomNavSubmitStatus::InvalidInput);
	FCustomNavTileResidencyRequest LoadAndUnload = FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {West});
	LoadAndUnload.UnloadTiles.Add(West);
	Env.TestRefused(TEXT("Tile loaded and unloaded"), Runtime.SubmitTileResidency(LoadAndUnload),
		ECustomNavSubmitStatus::InvalidInput);
	FCustomNavTileResidencyRequest NullChunk = FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West}, {});
	NullChunk.SetGeometry[0].Geometry.Add(nullptr);
	Env.TestRefused(TEXT("Null chunk"), Runtime.SubmitTileResidency(NullChunk), ECustomNavSubmitStatus::InvalidInput);
	Env.TestRefused(TEXT("No region id"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeRequest(FCustomNavRegionKey())),
		ECustomNavSubmitStatus::InvalidInput);
	Env.TestRefused(TEXT("Unknown region"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeRequest(FCustomNavRegionKey(TEXT("Nowhere")))),
		ECustomNavSubmitStatus::UnknownRegion);

	const FCustomNavBuildCompletion Load = FCustomNavResidencyTestScene::Apply(Env, TEXT("Load the west"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West, Middle}, {West}), ECustomNavBuildStatus::Success);
	FCustomNavTileResidencyRequest Stale = FCustomNavResidencyTestScene::MakeUnload(Key, {West});
	Stale.ExpectedRevision = Load.Revision - 1;
	Env.TestRefused(
		TEXT("Based on an older revision"), Runtime.SubmitTileResidency(Stale), ECustomNavSubmitStatus::StaleRevision);
	Stale.ExpectedRevision = Load.Revision;
	FCustomNavResidencyTestScene::Apply(
		Env, TEXT("Based on the current revision"), Stale, ECustomNavBuildStatus::Success);
	TestEqual(TEXT("Nothing is resident after the unload"), Runtime.GetStats().NumResidentTiles, 0);
	TestTrue(TEXT("Region removed"), Runtime.RemoveRegion(Key));
	Env.TestNothingHeld(TEXT("After the region was removed"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Each kind of region is changed only through its own submission, and a new coordinate frame forgets the old residency
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencyModeTest, "CustomNavigation.Residency.Mode", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencyModeTest::RunTest(const FString& Parameters)
{
	constexpr uint64 FirstFrame = 1;
	constexpr uint64 SecondFrame = 2;
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("CallerDriven"));
	const FCustomNavRegionKey AllTiles(TEXT("AllTiles"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavRegionBuildRequest Static =
		FCustomNavRuntimeTestScene::MakeFloorRegion(AllTiles, FVector::ZeroVector);
	static_cast<void>(Env.BuildRegion(Static));
	Env.TestRefused(TEXT("Residency of a region that builds every tile"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeRequest(AllTiles)),
		ECustomNavSubmitStatus::InvalidInput);

	FCustomNavRegionBuildRequest Region =
		FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyTestScene::RowSize);
	Region.CoordinateFrame = FirstFrame;
	FCustomNavRegionBuildRequest WithGeometry = Region;
	WithGeometry.Geometry.Add(FCustomNavResidencyTestScene::MakeFloor(Origin, West).Geometry[0]);
	Env.TestRefused(TEXT("Caller-driven region with geometry"), Runtime.SubmitRegion(WithGeometry),
		ECustomNavSubmitStatus::InvalidInput);
	static_cast<void>(Env.BuildRegion(Region));
	FCustomNavRegionUpdateRequest Update =
		FCustomNavRuntimeTestScene::MakeUpdate(Key, Static.Geometry, Region.Region.WorldBounds);
	Update.CoordinateFrame = FirstFrame;
	Env.TestRefused(
		TEXT("Update of a caller-driven region"), Runtime.SubmitUpdate(Update), ECustomNavSubmitStatus::InvalidInput);
	FCustomNavTileResidencyRequest FirstLoad =
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West, Middle}, {West});
	FirstLoad.CoordinateFrame = FirstFrame;
	FCustomNavResidencyTestScene::Apply(
		Env, TEXT("Load in the first frame"), FirstLoad, ECustomNavBuildStatus::Success);

	Region.CoordinateFrame = SecondFrame;
	static_cast<void>(Env.BuildRegion(Region));
	FCustomNavResidencyTestScene::TestTiles(*this, TEXT("In the second frame"), Runtime.GetCurrentMesh(Key), {});
	TestEqual(TEXT("The new frame has nothing resident"), Runtime.GetStats().NumResidentTiles, 0);
	Env.TestRefused(TEXT("Request in the old frame"), Runtime.SubmitTileResidency(FirstLoad),
		ECustomNavSubmitStatus::UnknownRegion);
	FCustomNavTileResidencyRequest WithoutInput = FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {West});
	WithoutInput.CoordinateFrame = SecondFrame;
	Env.TestRefused(TEXT("The new frame forgot the old input"), Runtime.SubmitTileResidency(WithoutInput),
		ECustomNavSubmitStatus::MissingInput);
	FirstLoad.CoordinateFrame = SecondFrame;
	FCustomNavResidencyTestScene::Apply(
		Env, TEXT("Load in the second frame"), FirstLoad, ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::TestTiles(
		*this, TEXT("Loaded in the second frame"), Runtime.GetCurrentMesh(Key), {West});
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A deck stacked over a floor keeps both surfaces through an unload and a reload
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavResidencyStackedTest, "CustomNavigation.Residency.Stacked", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavResidencyStackedTest::RunTest(const FString& Parameters)
{
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FIntPoint& East = FCustomNavResidencyTestScene::East;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("Stacked"));
	const FCustomNavResidencyTestScene::FCoords AllTiles = {West, Middle, East};
	const double DeckZ = Origin.Z + FCustomNavSpatialTestScene::DeckHeight;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	static_cast<void>(
		Env.BuildRegion(FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyTestScene::RowSize)));
	FCustomNavTileResidencyRequest Load = FCustomNavResidencyTestScene::MakeLoad(Key, Origin, AllTiles, AllTiles);
	FBox Deck =
		FCustomNavResidencyTestScene::GetTileBounds(Origin, Middle)
			.ExpandBy(FVector(-FCustomNavSpatialTestScene::DeckInset, -FCustomNavSpatialTestScene::DeckInset, 0.0));
	Deck.Min.Z = DeckZ;
	Deck.Max.Z = DeckZ;
	Load.SetGeometry[1].Geometry.Add(FCustomNavRuntimeTestScene::MakePlane(Deck));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Load with a deck"), Load, ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Loaded = Runtime.GetCurrentMesh(Key);
	if (!TestTrue(TEXT("Loaded with a deck"), Loaded.IsValid()))
	{
		return false;
	}

	const FVector Floor = FCustomNavResidencyTestScene::GetTileCenter(Origin, Middle);
	const FVector OnDeck(Floor.X, Floor.Y, DeckZ);
	const FCustomNavProjectionRequest FloorProjection = FCustomNavSpatialTestScene::MakeProjection(Key, Floor);
	const FCustomNavProjectionRequest DeckProjection = FCustomNavSpatialTestScene::MakeProjection(Key, OnDeck);
	const FCustomNavSpatialTestClient Client(*this, Runtime);
	Client.TestProjected(
		TEXT("Floor"), Client.Project(TEXT("Floor"), FloorProjection), FloorProjection, Loaded->Revision, Floor.Z);
	Client.TestProjected(
		TEXT("Deck"), Client.Project(TEXT("Deck"), DeckProjection), DeckProjection, Loaded->Revision, DeckZ);

	FCustomNavResidencyTestScene::Apply(Env, TEXT("Unload the middle"),
		FCustomNavResidencyTestScene::MakeUnload(Key, {Middle}), ECustomNavBuildStatus::Success);
	TestEqual(TEXT("The deck is unloaded with its tile"), Client.Project(TEXT("Unloaded deck"), DeckProjection).Status,
		ECustomNavQueryStatus::Unloaded);
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Load the middle again"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {}, {Middle}), ECustomNavBuildStatus::Success);
	const FCustomNavRegionMeshPtr Reloaded = Runtime.GetCurrentMesh(Key);
	FCustomNavResidencyTestScene::TestSameMesh(*this, TEXT("Reloaded"), Reloaded, Loaded);
	if (!Reloaded.IsValid())
	{
		return false;
	}
	Client.TestProjected(TEXT("Floor after the reload"), Client.Project(TEXT("Floor"), FloorProjection),
		FloorProjection, Reloaded->Revision, Floor.Z);
	Client.TestProjected(TEXT("Deck after the reload"), Client.Project(TEXT("Deck"), DeckProjection), DeckProjection,
		Reloaded->Revision, DeckZ);
	return true;
}

#endif
