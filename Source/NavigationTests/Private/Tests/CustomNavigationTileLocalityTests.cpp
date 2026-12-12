// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationTileBuildTimes.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Geometry/CustomNavigationHardcodedProvider.h"
#include "Data/Struct/CustomNavigationPathResult.h"
#include "Data/Struct/CustomNavigationTileInfo.h"
#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// An edit bakes only the tiles whose padded input it touches: one inside a tile, two near a seam, four at the corner
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileInteriorEditTest, "CustomNavigation.Tiles.InteriorEdit", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileInteriorEditTest::RunTest(const FString& Parameters)
{
	/** Inside tile (0, 0), at least a border away from both seams [cm]. */
	constexpr double InteriorOffset = -600.0;
	constexpr double InteriorHalfSize = 100.0;
	/** Route endpoints on both sides of the interior box, inside tile (0, 0) [cm]. */
	constexpr double RouteStartX = -900.0;
	constexpr double RouteGoalX = -300.0;
	/** 80 cm short of the X seam, so only the border of tile (1, 1) reaches it, and far from the Y seam [cm]. */
	const FVector NearSeamOffset(-140.0, 600.0, 0.0);
	const FVector2D NearSeamHalfExtent(60.0, 100.0);
	constexpr double CornerHalfSize = 50.0;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center(300.0, 200.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("InteriorEdit"), TEXT("Default"));
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	const FCustomNavRegionMeshPtr First = Env.BuildRegion(Key, Center);
	if (!First.IsValid())
	{
		return false;
	}
	const int32 BakedBefore = Subsystem.GetRegionStatus(Key).TilesBaked;
	TestEqual(TEXT("First build bakes every tile"), BakedBefore, FCustomNavTileTestEnv::NumTiles);

	const FVector InteriorCenter = Center + FVector(InteriorOffset, InteriorOffset, 0.0);
	const FBox Interior = Env.AddObstacle(InteriorCenter, FVector2D(InteriorHalfSize));
	Subsystem.InvalidateGeometry(Interior);
	Env.TestDirtyTiles(TEXT("Interior edit"), Key, {FIntPoint(0, 0)});
	const FCustomNavTileBuildTimes InteriorTimes = Env.BuildUntilIdle();
	TestEqual(TEXT("Interior edit: one tile baked"), InteriorTimes.Jobs, 1);
	const FCustomNavRegionMeshPtr Second = Subsystem.GetPublishedRegion(Key);
	if (!TestTrue(TEXT("Interior edit published"), Second.IsValid() && Second->Tiles.Num() == First->Tiles.Num()))
	{
		return false;
	}
	Env.TestRebuiltTiles(TEXT("Interior edit"), *Second, {FIntPoint(0, 0)});
	Env.TestTileLayout(TEXT("Interior edit"), *Second, Center);
	TestEqual(TEXT("Interior edit: baked counter"), Subsystem.GetRegionStatus(Key).TilesBaked, BakedBefore + 1);
	for (int32 Index = 0; Index < Second->Tiles.Num(); ++Index)
	{
		const FCustomNavTileInfo& Info = Second->Tiles[Index];
		const uint64 Expected = Info.Coord == FIntPoint(0, 0) ? Second->Revision : First->Tiles[Index].SourceRevision;
		TestEqual(*FString::Printf(TEXT("Interior edit: tile %s source revision"), *Info.Coord.ToString()),
			Info.SourceRevision, Expected);
	}
	const FVector Start = Center + FVector(RouteStartX, InteriorOffset, 0.0);
	const FVector Goal = Center + FVector(RouteGoalX, InteriorOffset, 0.0);
	const FCustomNavPathRequest Request = FCustomNavPathTestEnv::MakePathRequest(Key, Start, Goal);
	const FCustomNavPathResult Route = Subsystem.FindPath(Request);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Interior edit"), Route, Request);
	TestFalse(TEXT("Interior edit: the route goes around the box"),
		FCustomNavPathTestChecks::DoesRouteCross(Route.Waypoints, FCustomNavTileTestEnv::MakeRouteCheck(Interior)));

	const FBox NearSeam = Env.AddObstacle(Center + NearSeamOffset, NearSeamHalfExtent);
	Subsystem.InvalidateGeometry(NearSeam);
	Env.TestDirtyTiles(TEXT("Near-seam edit"), Key, {FIntPoint(0, 1), FIntPoint(1, 1)});
	TestEqual(TEXT("Near-seam edit: both tiles baked"), Env.BuildUntilIdle().Jobs, 2);
	const FCustomNavRegionMeshPtr Third = Subsystem.GetPublishedRegion(Key);
	if (Third.IsValid())
	{
		Env.TestRebuiltTiles(TEXT("Near-seam edit"), *Third, {FIntPoint(0, 1), FIntPoint(1, 1)});
	}

	const FBox Corner = Env.AddObstacle(Center, FVector2D(CornerHalfSize));
	Subsystem.InvalidateGeometry(Corner);
	Env.TestDirtyTiles(TEXT("Corner edit"), Key, {FIntPoint(0, 0), FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(1, 1)});
	TestEqual(TEXT("Corner edit: every tile baked"), Env.BuildUntilIdle().Jobs, FCustomNavTileTestEnv::NumTiles);
	TestEqual(TEXT("Baked counter after all edits"), Subsystem.GetRegionStatus(Key).TilesBaked,
		BakedBefore + 1 + 2 + FCustomNavTileTestEnv::NumTiles);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Removing the only bridge between two islands leaves both endpoints on the mesh and the route partial
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileRemovedCrossingTest, "CustomNavigation.Tiles.RemovedCrossing", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileRemovedCrossingTest::RunTest(const FString& Parameters)
{
	/** Two islands split by a 400 cm gap along the X seam, joined by one bridge across it [cm]. */
	constexpr double IslandOffsetX = 700.0;
	constexpr double IslandHalfWidth = 500.0;
	constexpr double BridgeOffsetY = -600.0;
	const FVector2D IslandHalfExtent(IslandHalfWidth, FCustomNavTileTestEnv::TileSize);
	const FVector2D BridgeHalfExtent(300.0, 150.0);
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	FCustomNavHardcodedGeometryProvider& Provider = Env.GetProvider();
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("RemovedCrossing"), TEXT("Default"));
	const FVector WestIsland = Center - FVector(IslandOffsetX, 0.0, 0.0);
	const FVector EastIsland = Center + FVector(IslandOffsetX, 0.0, 0.0);
	const FVector BridgeCenter = Center + FVector(0.0, BridgeOffsetY, 0.0);
	const FBox Bridge(BridgeCenter - FVector(BridgeHalfExtent, 0.0), BridgeCenter + FVector(BridgeHalfExtent, 0.0));
	Provider.AddPlane(WestIsland, IslandHalfExtent);
	Provider.AddPlane(EastIsland, IslandHalfExtent);
	Provider.AddPlane(BridgeCenter, BridgeHalfExtent);
	if (!Env.BuildRegion(Key, Center).IsValid())
	{
		return false;
	}
	const FVector West = WestIsland + FVector(0.0, BridgeOffsetY, 0.0);
	const FVector East = EastIsland + FVector(0.0, BridgeOffsetY, 0.0);
	Env.TestRouteBothWays(TEXT("Over the bridge"), Key, West, East);

	Provider.Clear();
	Provider.AddPlane(WestIsland, IslandHalfExtent);
	Provider.AddPlane(EastIsland, IslandHalfExtent);
	Subsystem.InvalidateGeometry(Bridge);
	Env.TestDirtyTiles(TEXT("Bridge removed"), Key, {FIntPoint(0, 0), FIntPoint(1, 0)});
	TestEqual(TEXT("Bridge removed: seam tiles baked"), Env.BuildUntilIdle().Jobs, 2);
	const uint64 Published = Subsystem.GetRegionStatus(Key).PublishedRevision;
	TestEqual(TEXT("Bridge removed: published"), Published, Subsystem.GetRegionStatus(Key).DesiredRevision);

	const FCustomNavPathResult Forward = Subsystem.FindPath(FCustomNavPathTestEnv::MakePathRequest(Key, West, East));
	const FCustomNavPathResult Backward = Subsystem.FindPath(FCustomNavPathTestEnv::MakePathRequest(Key, East, West));
	TestEqual(TEXT("West to east is partial"), Forward.Status, ECustomNavPathStatus::Partial);
	TestEqual(TEXT("East to west is partial"), Backward.Status, ECustomNavPathStatus::Partial);
	TestEqual(TEXT("West to east: published revision"), Forward.Revision, Published);
	TestEqual(TEXT("East to west: published revision"), Backward.Revision, Published);
	if (Forward.Waypoints.Num() > 0 && Backward.Waypoints.Num() > 0)
	{
		TestTrue(TEXT("West to east stops on the west island"), Forward.Waypoints.Last().X < Center.X);
		TestTrue(TEXT("East to west stops on the east island"), Backward.Waypoints.Last().X > Center.X);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A tile whose geometry is gone publishes as empty and its old polygons disappear
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileEmptyTileTest, "CustomNavigation.Tiles.EmptyTile", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileEmptyTileTest::RunTest(const FString& Parameters)
{
	constexpr double TileHalfSize = FCustomNavTileTestEnv::TileSize / 2.0;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center(-500.0, -800.0, 20.0);
	const FCustomNavRegionKey Key(TEXT("EmptyTile"), TEXT("Default"));
	const TArray<FIntPoint> Kept = {FIntPoint(0, 0), FIntPoint(1, 0), FIntPoint(0, 1)};
	const FIntPoint Emptied(1, 1);
	for (const FIntPoint& Coord : Kept)
	{
		Env.AddFloor(FCustomNavTileTestEnv::GetTileCenter(Center, Coord), TileHalfSize);
	}
	Env.AddFloor(FCustomNavTileTestEnv::GetTileCenter(Center, Emptied), TileHalfSize);
	const FCustomNavRegionMeshPtr First = Env.BuildRegion(Key, Center);
	if (!First.IsValid())
	{
		return false;
	}
	const int32 EmptiedIndex = FCustomNavTileTestEnv::GetTileIndex(Emptied);
	TestTrue(TEXT("Tile (1, 1) starts walkable"), First->Tiles[EmptiedIndex].NumPolygons > 0);
	const FVector EmptiedCenter = FCustomNavTileTestEnv::GetTileCenter(Center, Emptied);
	Env.TestRouteBothWays(TEXT("Into tile (1, 1) before the removal"), Key,
		FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0)), EmptiedCenter);

	Env.GetProvider().Clear();
	for (const FIntPoint& Coord : Kept)
	{
		Env.AddFloor(FCustomNavTileTestEnv::GetTileCenter(Center, Coord), TileHalfSize);
	}
	// The removed plane touches every seam, so its bounds reach every tile's padded input.
	Subsystem.InvalidateGeometry(FCustomNavTileTestEnv::GetTileBounds(Center, Emptied));
	TestEqual(TEXT("Removal: every tile baked"), Env.BuildUntilIdle().Jobs, FCustomNavTileTestEnv::NumTiles);
	const FCustomNavRegionMeshPtr Second = Subsystem.GetPublishedRegion(Key);
	if (!TestTrue(TEXT("Removal published"), Second.IsValid()))
	{
		return false;
	}
	Env.TestTileLayout(TEXT("Removal"), *Second, Center);
	const FCustomNavTileInfo& Info = Second->Tiles[EmptiedIndex];
	TestTrue(TEXT("Tile (1, 1) rebuilt"), static_cast<bool>(Info.bRebuilt));
	TestEqual(TEXT("Tile (1, 1) has no polygons"), Info.NumPolygons, 0);
	TestEqual(TEXT("Tile (1, 1) has no Detour data"), Info.DataSize, 0);
	TestEqual(TEXT("Removal: state"), Subsystem.GetRegionStatus(Key).State, ECustomNavRegionState::Ready);

	const FVector Start = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0));
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Goal in the emptied tile"),
		Subsystem.FindPath(FCustomNavPathTestEnv::MakePathRequest(Key, Start, EmptiedCenter)),
		ECustomNavPathStatus::GoalOffMesh);
	Env.TestRouteBothWays(
		TEXT("Across the remaining seam"), Key, Start, FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTilePaddedInvalidationTest, "CustomNavigation.Tiles.PaddedInvalidation", FCustomNavTileTestEnv::Flags)

bool FCustomNavTilePaddedInvalidationTest::RunTest(const FString& Parameters)
{
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("PaddedInvalidation"), TEXT("Default"));
	FCustomNavRegionRequest Request;
	Request.Key = Key;
	Request.WorldBounds = FCustomNavTileTestEnv::MakeRegionBounds(Center);
	Request.Settings = FCustomNavTileTestEnv::MakeSettings(true);
	Request.Settings.AgentRadius = 0.0f;
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	const uint64 InitialRevision = Subsystem.RequestRegionBuild(Request);
	Env.BuildUntilIdle();
	const FCustomNavRegionMeshPtr Initial = Subsystem.GetPublishedRegion(Key);
	if (!TestTrue(TEXT("Zero-radius tiles published"), Initial.IsValid()))
	{
		return false;
	}

	constexpr double BeyondInputCells = 3.5;
	constexpr double InsideInputCells = 2.5;
	constexpr double EditHalfExtent = 2.0;
	const double EdgeX = Request.WorldBounds.Min.X;
	const double WestTileY = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0)).Y;
	const FVector Extent(EditHalfExtent);
	Subsystem.InvalidateGeometry(
		FBox::BuildAABB(FVector(EdgeX - BeyondInputCells * Request.Settings.CellSize, WestTileY, Center.Z), Extent));
	TestEqual(TEXT("An edit beyond every tile input does not advance the revision"),
		Subsystem.GetRegionStatus(Key).DesiredRevision, InitialRevision);
	TestTrue(TEXT("The region stays queryable"), Subsystem.GetPublishedRegion(Key) == Initial);
	TestEqual(TEXT("No rebuild is queued"), Subsystem.NumPendingRegions(), 0);

	Subsystem.InvalidateGeometry(
		FBox::BuildAABB(FVector(EdgeX - InsideInputCells * Request.Settings.CellSize, WestTileY, Center.Z), Extent));
	Env.TestDirtyTiles(TEXT("An edit in the padded input"), Key, {FIntPoint(0, 0)});
	TestEqual(TEXT("Only the overlapping tile rebakes"), Env.BuildUntilIdle().Jobs, 1);

	// The default five-cell border extends beyond the four-cell clip margin.
	Request.Settings = FCustomNavTileTestEnv::MakeSettings(true);
	Subsystem.RequestRegionBuild(Request);
	Env.BuildUntilIdle();
	constexpr double BeyondClipCells = 4.5;
	Subsystem.InvalidateGeometry(
		FBox::BuildAABB(FVector(EdgeX - BeyondClipCells * Request.Settings.CellSize, WestTileY, Center.Z), Extent));
	Env.TestDirtyTiles(TEXT("An edit beyond clipping still overlaps the padded input"), Key, {FIntPoint(0, 0)});
	TestEqual(TEXT("The extended input also rebakes only one tile"), Env.BuildUntilIdle().Jobs, 1);
	return true;
}

#endif
