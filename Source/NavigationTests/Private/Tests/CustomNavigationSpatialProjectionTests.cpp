// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationSpatialTestClient.h"
#include "Tests/CustomNavigationSpatialTestScene.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Over stacked floors a projection keeps to its box and picks the nearest floor in it
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavProjectionStackedFloorsTest,
	"CustomNavigation.Runtime.Projection.StackedFloors", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavProjectionStackedFloorsTest::RunTest(const FString& Parameters)
{
	using FScene = FCustomNavSpatialTestScene;
	constexpr double AboveSurface = 10.0;
	constexpr double NearerDeck = 80.0;
	constexpr double NearerFloor = 100.0;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("ProjectionStacked"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FCustomNavRegionMeshPtr Mesh = Env.BuildRegion(FScene::MakeStackedRegion(Key, Center));
	if (!Mesh.IsValid())
	{
		return false;
	}
	const FCustomNavSpatialTestClient Client(*this, Env.GetRuntime());
	const FVector Column = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0));
	const double DeckZ = Center.Z + FScene::DeckHeight;

	const FCustomNavProjectionRequest OnFloor = FScene::MakeProjection(Key, Column + FVector(0.0, 0.0, AboveSurface));
	const FCustomNavProjectionResult Floor = Client.Project(TEXT("Above the floor"), OnFloor);
	Client.TestProjected(TEXT("Above the floor"), Floor, OnFloor, Mesh->Revision, Center.Z);
	TestEqual(TEXT("Above the floor: walkable area"), Floor.Area, CustomNavigation::Area::Walkable);
	const FCustomNavProjectionRequest OnDeck =
		FScene::MakeProjection(Key, FVector(Column.X, Column.Y, DeckZ + AboveSurface));
	const FCustomNavProjectionResult Deck = Client.Project(TEXT("Above the deck"), OnDeck);
	Client.TestProjected(TEXT("Above the deck"), Deck, OnDeck, Mesh->Revision, DeckZ);
	TestFalse(TEXT("The floors are different polygons"), Floor.Polygon == Deck.Polygon);

	// A box tall enough for both floors holds two surfaces; the nearer one wins.
	FCustomNavProjectionRequest Tall = FScene::MakeProjection(Key, Column + FVector(0.0, 0.0, NearerFloor));
	Tall.Extent.Z = FScene::DeckHeight + NearerFloor;
	Client.TestProjected(
		TEXT("Nearer the floor"), Client.Project(TEXT("Nearer the floor"), Tall), Tall, Mesh->Revision, Center.Z);
	Tall.Point.Z = DeckZ - NearerDeck;
	Client.TestProjected(
		TEXT("Nearer the deck"), Client.Project(TEXT("Nearer the deck"), Tall), Tall, Mesh->Revision, DeckZ);
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A box across a seam finds the surface of the neighbouring tile, and nothing when the box misses it
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavProjectionSeamBoxTest, "CustomNavigation.Runtime.Projection.SeamBox", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavProjectionSeamBoxTest::RunTest(const FString& Parameters)
{
	using FScene = FCustomNavSpatialTestScene;
	constexpr double SeamDistance = 50.0;
	constexpr double WideExtent = 200.0;
	constexpr double NarrowExtent = 30.0;
	constexpr double ThinExtent = 30.0;
	const FVector Center(400.0, -200.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("ProjectionSeam"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FCustomNavRegionMeshPtr Mesh = Env.BuildRegion(FScene::MakeStepRegion(Key, Center));
	if (!Mesh.IsValid())
	{
		return false;
	}
	const FCustomNavSpatialTestClient Client(*this, Env.GetRuntime());
	// Over tile (0, 1) next to the X seam, at the height of the raised tile (1, 1). The box is too thin to reach the
	// floor of its own tile, so only the raised tile beyond the seam can hold a point inside it.
	const double StepZ = Center.Z + FScene::StepHeight;
	const FVector TileCenter = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 1));
	FCustomNavProjectionRequest Request =
		FScene::MakeProjection(Key, FVector(Center.X - SeamDistance, TileCenter.Y, StepZ));
	Request.Extent = FVector(WideExtent, WideExtent, ThinExtent);
	const FCustomNavProjectionResult Across = Client.Project(TEXT("Across the seam"), Request);
	Client.TestProjected(TEXT("Across the seam"), Across, Request, Mesh->Revision, StepZ);
	TestTrue(TEXT("Across the seam: in the raised tile"), FScene::IsOverTile(Center, FIntPoint(1, 1), Across.Location));

	Request.Extent.X = NarrowExtent;
	const FCustomNavProjectionResult Short = Client.Project(TEXT("Short of the seam"), Request);
	TestEqual(TEXT("Short of the seam: no surface"), Short.Status, ECustomNavQueryStatus::NoSurface);
	TestTrue(TEXT("Short of the seam: revision"), Short.Revision == Mesh->Revision);
	TestFalse(TEXT("Short of the seam: no polygon"), Short.Polygon.IsSet());
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// An area filter hides polygons; no surface is told apart from no mesh
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavProjectionAreaFilterTest, "CustomNavigation.Runtime.Projection.AreaFilter",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavProjectionAreaFilterTest::RunTest(const FString& Parameters)
{
	using FScene = FCustomNavSpatialTestScene;
	constexpr double AboveSurface = 10.0;
	constexpr double FarAbove = 1000.0;
	constexpr double WideExtent = 200.0;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("ProjectionFilter"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FCustomNavSpatialTestClient Client(*this, Env.GetRuntime());
	const double StripX = Center.X + (FScene::StripMinOffset + FScene::StripMaxOffset) / 2.0;
	const FVector StripPoint(
		StripX, FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 0)).Y, Center.Z + AboveSurface);
	FCustomNavProjectionRequest Request = FScene::MakeProjection(Key, StripPoint);
	Client.TestUnavailable(TEXT("Before the region exists"), Client.Project(TEXT("Before the region exists"), Request));
	const FCustomNavRegionMeshPtr Mesh = Env.BuildRegion(FScene::MakeStripRegion(Key, Center));
	if (!Mesh.IsValid())
	{
		return false;
	}

	const FCustomNavProjectionResult Strip = Client.Project(TEXT("On the strip"), Request);
	Client.TestProjected(TEXT("On the strip"), Strip, Request, Mesh->Revision, Center.Z);
	TestEqual(TEXT("On the strip: its area"), Strip.Area, FScene::StripArea);

	Request.Filter.ExcludeArea(FScene::StripArea);
	const FCustomNavProjectionResult Hidden = Client.Project(TEXT("Strip excluded"), Request);
	TestEqual(TEXT("Strip excluded: no surface"), Hidden.Status, ECustomNavQueryStatus::NoSurface);
	TestTrue(TEXT("Strip excluded: revision"), Hidden.Revision == Mesh->Revision);
	Request.Extent.X = WideExtent;
	const FCustomNavProjectionResult Beside = Client.Project(TEXT("Beside the strip"), Request);
	Client.TestProjected(TEXT("Beside the strip"), Beside, Request, Mesh->Revision, Center.Z);
	TestEqual(TEXT("Beside the strip: walkable area"), Beside.Area, CustomNavigation::Area::Walkable);

	const FCustomNavProjectionRequest Above = FScene::MakeProjection(Key, StripPoint + FVector(0.0, 0.0, FarAbove));
	const FCustomNavProjectionResult Nothing = Client.Project(TEXT("Far above"), Above);
	TestEqual(TEXT("Far above: no surface"), Nothing.Status, ECustomNavQueryStatus::NoSurface);
	TestTrue(TEXT("Far above: revision"), Nothing.Revision == Mesh->Revision);
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

#endif
