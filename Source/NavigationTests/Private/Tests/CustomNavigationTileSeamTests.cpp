// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationTileBuildTimes.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Navigation/CustomNavigationHardcodedProvider.h"
#include "Navigation/CustomNavigationPathResult.h"
#include "Navigation/CustomNavigationTileInfo.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Routes cross both seams in both directions, also in a region away from the world origin
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileSeamCrossingTest, "CustomNavigation.Tiles.SeamCrossing", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileSeamCrossingTest::RunTest(const FString& Parameters)
{
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const TArray<FVector> Centers = {FVector::ZeroVector, FVector(4300.0, -2700.0, 150.0)};
	const TArray<FName> RegionIds = {TEXT("SeamAtOrigin"), TEXT("SeamTranslated")};
	const TArray<FIntPoint> AllTiles = {FIntPoint(0, 0), FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(1, 1)};
	for (int32 Index = 0; Index < Centers.Num(); ++Index)
	{
		const FVector& Center = Centers[Index];
		const FCustomNavRegionKey Key(RegionIds[Index], TEXT("Default"));
		Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
		const FCustomNavRegionMeshPtr Mesh = Env.BuildRegion(Key, Center);
		if (!Mesh.IsValid())
		{
			return false;
		}
		const FString Name = Key.ToString();
		Env.TestTileLayout(Name, *Mesh, Center);
		Env.TestRebuiltTiles(Name, *Mesh, AllTiles);
		TestTrue(*FString::Printf(TEXT("%s: Detour mesh"), *Name), Mesh->DetourMesh.IsValid());
		for (const FCustomNavTileInfo& Info : Mesh->Tiles)
		{
			TestTrue(
				*FString::Printf(TEXT("%s: tile %s walkable"), *Name, *Info.Coord.ToString()), Info.NumPolygons > 0);
		}

		const FVector Tile00 = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0));
		const FVector Tile10 = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 0));
		const FVector Tile01 = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 1));
		const FVector Tile11 = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 1));
		Env.TestRouteBothWays(FString::Printf(TEXT("%s: X seam at minimum Y"), *Name), Key, Tile00, Tile10);
		Env.TestRouteBothWays(FString::Printf(TEXT("%s: X seam at maximum Y"), *Name), Key, Tile01, Tile11);
		Env.TestRouteBothWays(FString::Printf(TEXT("%s: Y seam at minimum X"), *Name), Key, Tile00, Tile01);
		Env.TestRouteBothWays(FString::Printf(TEXT("%s: Y seam at maximum X"), *Name), Key, Tile10, Tile11);
		Env.TestRouteBothWays(FString::Printf(TEXT("%s: both seams at the corner"), *Name), Key, Tile00, Tile11);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A wall moved across the X seam rebuilds the tiles on both sides of it, and the route goes around its new footprint
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileSeamObstacleTest, "CustomNavigation.Tiles.SeamObstacle", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileSeamObstacleTest::RunTest(const FString& Parameters)
{
	/** Both wall positions straddle the X seam and stay clear of the Y seam's border [cm]. */
	constexpr double WallHalfWidth = 150.0;
	constexpr double ParkedOffsetY = -1000.0;
	constexpr double ParkedHalfLength = 150.0;
	constexpr double BlockingOffsetY = -600.0;
	constexpr double BlockingHalfLength = 300.0;
	constexpr int32 SeamTiles = 2;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("SeamObstacle"), TEXT("Default"));
	const FVector ParkedCenter = Center + FVector(0.0, ParkedOffsetY, 0.0);
	const FVector BlockingCenter = Center + FVector(0.0, BlockingOffsetY, 0.0);
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	const FBox Parked = Env.AddObstacle(ParkedCenter, FVector2D(WallHalfWidth, ParkedHalfLength));
	const FCustomNavRegionMeshPtr First = Env.BuildRegion(Key, Center);
	if (!First.IsValid())
	{
		return false;
	}
	const FVector Start = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0));
	const FVector Goal = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 0));
	const FCustomNavPathRequest Request = FCustomNavPathTestEnv::MakePathRequest(Key, Start, Goal);
	const FCustomNavPathResult Before = Subsystem.FindPath(Request);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Before the move"), Before, Request);

	// Move the wall onto the straight line between the endpoints; report where it was and where it is now.
	Env.GetProvider().Clear();
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	const FBox Blocking = Env.AddObstacle(BlockingCenter, FVector2D(WallHalfWidth, BlockingHalfLength));
	const FBox BlockingCheck = FCustomNavTileTestEnv::MakeRouteCheck(Blocking);
	TestTrue(TEXT("Before the move: the route runs through the new footprint"),
		FCustomNavPathTestChecks::DoesRouteCross(Before.Waypoints, BlockingCheck));
	Subsystem.InvalidateGeometry(Parked);
	Subsystem.InvalidateGeometry(Blocking);
	Env.TestDirtyTiles(TEXT("Wall moved"), Key, {FIntPoint(0, 0), FIntPoint(1, 0)});
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Batch pending"), Subsystem.FindPath(Request), ECustomNavPathStatus::MeshUnavailable);

	const FCustomNavTileBuildTimes Times = Env.BuildUntilIdle();
	TestEqual(TEXT("Only the seam tiles were baked"), Times.Jobs, SeamTiles);
	const FCustomNavRegionMeshPtr Moved = Subsystem.GetPublishedRegion(Key);
	if (!TestTrue(TEXT("Moved wall published"), Moved.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("Moved wall: matching revision"), Moved->Revision, Subsystem.GetRegionStatus(Key).DesiredRevision);
	Env.TestRebuiltTiles(TEXT("Moved wall"), *Moved, {FIntPoint(0, 0), FIntPoint(1, 0)});
	Env.TestTileLayout(TEXT("Moved wall"), *Moved, Center);
	const FCustomNavPathResult After = Subsystem.FindPath(Request);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("After the move"), After, Request);
	TestEqual(TEXT("After the move: route from the new revision"), After.Revision, Moved->Revision);
	TestFalse(TEXT("After the move: the route goes around the wall"),
		FCustomNavPathTestChecks::DoesRouteCross(After.Waypoints, BlockingCheck));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Geometry past the region does not leak into the outer tiles, which still reach the region's edge
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileOuterBoundaryTest, "CustomNavigation.Tiles.OuterBoundary", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileOuterBoundaryTest::RunTest(const FString& Parameters)
{
	/** The floor runs this far past every side of the region [cm]. */
	constexpr double FloorOverhang = 800.0;
	/** Endpoints this far inside the edge lie on the mesh only if the outer tiles were not eroded at the edge [cm]. */
	constexpr double EdgeInset = 20.0;
	/** Off-mesh probe beyond the default projection extent [cm]. */
	constexpr double OutsideOffset = 150.0;
	/** Polygon edges on the region boundary are cell aligned; allow one cell [cm]. */
	constexpr double EdgeTolerance = FCustomNavTileTestEnv::CellSize;
	/** A post fully outside the region but inside the 80 cm clip slack of the outer tiles [cm]. */
	constexpr double PastEdgeOffset = 40.0;
	constexpr double PastEdgeHalfSize = 20.0;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center(-2000.0, 1500.0, 50.0);
	const FCustomNavRegionKey Key(TEXT("OuterBoundary"), TEXT("Default"));
	const FBox Region = FCustomNavTileTestEnv::MakeRegionBounds(Center);
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize + FloorOverhang);
	const FCustomNavRegionMeshPtr Mesh = Env.BuildRegion(Key, Center);
	if (!Mesh.IsValid())
	{
		return false;
	}
	Env.TestTileLayout(TEXT("Outer boundary"), *Mesh, Center);
	const FBox Allowed =
		Region.ExpandBy(FVector(FCustomNavTileTestEnv::CoreTolerance, FCustomNavTileTestEnv::CoreTolerance, 0.0));
	TestTrue(*FString::Printf(TEXT("Mesh %s within the region"), *Mesh->MeshBounds.ToString()),
		Allowed.IsInsideOrOnXY(Mesh->MeshBounds.Min) && Allowed.IsInsideOrOnXY(Mesh->MeshBounds.Max));
	TestTrue(*FString::Printf(TEXT("Mesh %s reaches the region edge"), *Mesh->MeshBounds.ToString()),
		Mesh->MeshBounds.Min.X <= Region.Min.X + EdgeTolerance && Mesh->MeshBounds.Max.X >= Region.Max.X - EdgeTolerance
			&& Mesh->MeshBounds.Min.Y <= Region.Min.Y + EdgeTolerance
			&& Mesh->MeshBounds.Max.Y >= Region.Max.Y - EdgeTolerance);

	const FVector NearMinEdge(Region.Min.X + EdgeInset, Region.Min.Y + EdgeInset, Center.Z);
	const FVector NearMaxEdge(Region.Max.X - EdgeInset, Region.Max.Y - EdgeInset, Center.Z);
	Env.TestRouteBothWays(TEXT("Corner to corner along the boundary"), Key, NearMinEdge, NearMaxEdge);
	const FVector Outside(Region.Min.X - OutsideOffset, Center.Y, Center.Z);
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Start outside the region"),
		Subsystem.FindPath(FCustomNavPathTestEnv::MakePathRequest(Key, Outside, NearMaxEdge)),
		ECustomNavPathStatus::StartOffMesh);

	// The outer tile rasterizes geometry within the clip slack past the edge, so an edit there must rebuild it.
	const FVector PastEdgeCenter(
		Region.Min.X - PastEdgeOffset, Center.Y - FCustomNavTileTestEnv::TileSize / 2.0, Center.Z);
	const FBox PastEdge = Env.AddObstacle(PastEdgeCenter, FVector2D(PastEdgeHalfSize));
	Subsystem.InvalidateGeometry(PastEdge);
	Env.TestDirtyTiles(TEXT("Edit past the edge"), Key, {FIntPoint(0, 0)});
	TestEqual(TEXT("Edit past the edge: one tile baked"), Env.BuildUntilIdle().Jobs, 1);
	return true;
}

#endif
