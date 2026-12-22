// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTileScene.h"
#include "Tests/CustomNavigationSpatialTestClient.h"
#include "Tests/CustomNavigationSpatialTestScene.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Misc/AutomationTest.h"
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A point resolves to the key of its tile only in a known region, in the region's frame and inside its grid
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeResolveTileTest, "CustomNavigation.Runtime.ResolveTile", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeResolveTileTest::RunTest(const FString& Parameters)
{
	constexpr uint64 Frame = 7;
	const FVector Center(1000.0, -500.0, 50.0);
	const FCustomNavRegionKey Key(TEXT("ResolveTile"));
	FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center);
	Region.CoordinateFrame = Frame;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavSubmitResult Setup = Runtime.SubmitRegion(Region);
	Env.TestBuild(TEXT("Streaming setup"),
		Env.WaitForBuild(TEXT("Streaming setup"), Env.TestAccepted(TEXT("Streaming setup"), Setup)),
		ECustomNavBuildStatus::NoGeometry, true);
	FCustomNavTileResolveRequest Request;
	Request.Region = Key;
	Request.CoordinateFrame = Frame;
	for (const FIntPoint& Coord : FCustomNavRuntimeTileScene::GetCoords())
	{
		Request.Point = FCustomNavTileTestEnv::GetTileCenter(Center, Coord);
		FCustomNavTileKey Expected;
		Expected.Region = Key;
		Expected.Coord = Coord;
		Expected.CoordinateFrame = Frame;
		Expected.GridRevision = Setup.GridRevision;
		const FCustomNavTileResolveResult Result = Runtime.ResolveTile(Request);
		TestTrue(FString::Printf(TEXT("%s is resolved"), *Expected.ToString()), Result.IsResolved());
		TestTrue(FString::Printf(TEXT("%s is the key"), *Expected.ToString()), Result.Key == Expected);
	}

	FCustomNavTileKey ManualKey;
	ManualKey.Region = Key;
	ManualKey.CoordinateFrame = Frame;
	ManualKey.Coord = FIntPoint(0, 0);
	FCustomNavTileLoadRequest ManualLoad = FCustomNavRuntimeTileScene::MakeLoad(
		ManualKey, FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(Center));
	Env.TestRefused(TEXT("A key with no grid identity cannot address the region"), Runtime.SubmitTileLoad(ManualLoad),
		ECustomNavSubmitStatus::UnknownRegion);
	ManualLoad.Key.GridRevision = Setup.GridRevision;
	TestTrue(TEXT("A key constructed from the accepted grid revision is usable"), Env.LoadTile(ManualLoad) != 0);

	FCustomNavTileResolveRequest OtherFrame = Request;
	++OtherFrame.CoordinateFrame;
	TestEqual(TEXT("Point in another frame"), Runtime.ResolveTile(OtherFrame).Status,
		ECustomNavTileResolveStatus::UnknownRegion);
	FCustomNavTileResolveRequest OtherRegion = Request;
	OtherRegion.Region = FCustomNavRegionKey(TEXT("ResolveTileUnknown"));
	TestEqual(TEXT("Point of an unknown region"), Runtime.ResolveTile(OtherRegion).Status,
		ECustomNavTileResolveStatus::UnknownRegion);
	FCustomNavTileResolveRequest NotFinite = Request;
	NotFinite.Point.Z = std::numeric_limits<double>::quiet_NaN();
	TestEqual(TEXT("Point that is not finite"), Runtime.ResolveTile(NotFinite).Status,
		ECustomNavTileResolveStatus::InvalidPoint);

	FCustomNavTileResolveRequest Outside = Request;
	Outside.Point = Region.Region.WorldBounds.Max;
	const FCustomNavTileResolveResult OnOuterMax = Runtime.ResolveTile(Outside);
	TestEqual(TEXT("Point on the outer maximum"), OnOuterMax.Status, ECustomNavTileResolveStatus::OutsideGrid);
	Env.TestRefused(TEXT("Load with the key of an unresolved point"),
		Runtime.SubmitTileLoad(
			FCustomNavRuntimeTileScene::MakeLoad(OnOuterMax.Key, FCustomNavRuntimeTileScene::FirstInput, {})),
		ECustomNavSubmitStatus::InvalidInput);

	Runtime.Shutdown();
	TestEqual(TEXT("Point after the shutdown"), Runtime.ResolveTile(Request).Status,
		ECustomNavTileResolveStatus::UnknownRegion);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Two storeys over one tile share its key and are loaded, unloaded and loaded again together
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeTileStackedFloorsTest, "CustomNavigation.Runtime.TileStackedFloors",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileStackedFloorsTest::RunTest(const FString& Parameters)
{
	using FScene = FCustomNavSpatialTestScene;
	const FVector Center(400.0, -200.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("TileStackedFloors"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center)))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FVector OnFloor = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0));
	const FVector OnDeck = OnFloor + FVector(0.0, 0.0, FScene::DeckHeight);
	FCustomNavTileResolveRequest Resolve;
	Resolve.Region = Key;
	Resolve.Point = OnFloor;
	const FCustomNavTileResolveResult FloorTile = Runtime.ResolveTile(Resolve);
	Resolve.Point = OnDeck;
	const FCustomNavTileResolveResult DeckTile = Runtime.ResolveTile(Resolve);
	TestTrue(TEXT("Both storeys are resolved"), FloorTile.IsResolved() && DeckTile.IsResolved());
	TestTrue(TEXT("Both storeys share one key"), FloorTile.Key == DeckTile.Key);

	const FCustomNavTileLoadRequest Load = FCustomNavRuntimeTileScene::MakeLoad(
		FloorTile.Key, FCustomNavRuntimeTileScene::FirstInput, FScene::MakeStackedRegion(Key, Center).Geometry);
	const FCustomNavProjectionRequest FloorProjection = FScene::MakeProjection(Key, OnFloor);
	const FCustomNavProjectionRequest DeckProjection = FScene::MakeProjection(Key, OnDeck);
	const FCustomNavSpatialTestClient Client(*this, Runtime);
	uint64 LastGeneration = 0;
	for (const TCHAR* const Round : {TEXT("First load"), TEXT("Reload")})
	{
		const uint64 Generation = Env.LoadTile(Load);
		const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
		if (!TestTrue(FString::Printf(TEXT("%s: published"), Round), Mesh.IsValid()))
		{
			return false;
		}
		TestTrue(FString::Printf(TEXT("%s: new generation"), Round), Generation > LastGeneration);
		TestEqual(FString::Printf(TEXT("%s: one tile"), Round), Mesh->Tiles.Num(), 1);
		const FCustomNavProjectionResult Floor = Client.Project(Round, FloorProjection);
		const FCustomNavProjectionResult Deck = Client.Project(Round, DeckProjection);
		Client.TestProjected(Round, Floor, FloorProjection, Mesh->Revision, OnFloor.Z);
		Client.TestProjected(Round, Deck, DeckProjection, Mesh->Revision, OnDeck.Z);
		TestFalse(FString::Printf(TEXT("%s: separate polygons"), Round), Floor.Polygon == Deck.Polygon);

		const FCustomNavTileCompletion Unloaded =
			Env.UnloadTile(FCustomNavRuntimeTileScene::MakeUnload(DeckTile.Key, Generation));
		Env.TestTile(TEXT("Unload"), Unloaded, ECustomNavBuildStatus::NoGeometry);
		Client.TestUnavailable(TEXT("Unloaded floor"), Client.Project(TEXT("Unloaded floor"), FloorProjection));
		Client.TestUnavailable(TEXT("Unloaded deck"), Client.Project(TEXT("Unloaded deck"), DeckProjection));
		LastGeneration = Generation;
	}
	return true;
}

#endif
