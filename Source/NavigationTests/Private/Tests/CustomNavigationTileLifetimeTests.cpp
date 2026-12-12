// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationTileBuildListener.h"
#include "Tests/CustomNavigationTileBuildTimes.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Data/Struct/CustomNavigationPathResult.h"
#include "Data/Struct/CustomNavigationTileInfo.h"
#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Misc/AutomationTest.h"
#include "Misc/CoreDelegates.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A tile job that outlives its region, removed or re-created, never publishes
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileRemoveRecreateTest, "CustomNavigation.Tiles.RemoveRecreate", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileRemoveRecreateTest::RunTest(const FString& Parameters)
{
	constexpr double TileOffset = FCustomNavTileTestEnv::TileSize / 2.0;
	constexpr double BoxHalfSize = 100.0;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center(-300.0, -700.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("RemoveRecreate"), TEXT("Default"));
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);

	// The first tile job of the region is still on the worker when the region is removed and requested again.
	TestTrue(TEXT("First request accepted"), Env.RequestRegion(Key, Center) > 0);
	Env.Flush();
	TestTrue(TEXT("Tile (0, 0) is baking"), Subsystem.IsBuildRunning());
	Subsystem.RemoveRegion(Key);
	TestTrue(TEXT("Second request accepted"), Env.RequestRegion(Key, Center) > 0);
	Env.RunJobs();
	const FCustomNavRegionStatus Recreated = Subsystem.GetRegionStatus(Key);
	TestEqual(TEXT("Recreated: the old job is discarded"), Recreated.DiscardedCompletions, 1);
	TestEqual(TEXT("Recreated: no tile baked yet"), Recreated.TilesBaked, 0);
	TestFalse(TEXT("Recreated: nothing published"), Subsystem.GetPublishedRegion(Key, true).IsValid());
	TestEqual(TEXT("Recreated: every tile baked"), Env.BuildUntilIdle().Jobs, FCustomNavTileTestEnv::NumTiles);
	const FCustomNavRegionMeshPtr Mesh = Subsystem.GetPublishedRegion(Key);
	if (!TestTrue(TEXT("Recreated region published"), Mesh.IsValid()))
	{
		return false;
	}
	Env.TestRebuiltTiles(
		TEXT("Recreated"), *Mesh, {FIntPoint(0, 0), FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(1, 1)});
	TestEqual(
		TEXT("Recreated: baked counter"), Subsystem.GetRegionStatus(Key).TilesBaked, FCustomNavTileTestEnv::NumTiles);
	const FVector Tile00 = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0));
	const FVector Tile11 = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 1));
	Env.TestRouteBothWays(TEXT("Recreated"), Key, Tile00, Tile11);

	// Removal with one tile of a batch staged and the next one on the worker.
	const FCustomNavTileBuildListener Listener(Subsystem, Key);
	const FBox SeamBox = Env.AddObstacle(Center + FVector(0.0, -TileOffset, 0.0), FVector2D(BoxHalfSize));
	Subsystem.InvalidateGeometry(SeamBox);
	Env.Flush();
	Env.RunJobs();
	Env.Flush();
	TestTrue(TEXT("Tile (1, 0) is baking"), Subsystem.IsBuildRunning());
	Subsystem.RemoveRegion(Key);
	Env.RunJobs();
	TestFalse(TEXT("Removed: the region is gone"), Subsystem.GetRegionKeys().Contains(Key));
	TestFalse(TEXT("Removed: nothing published"), Subsystem.GetPublishedRegion(Key, true).IsValid());
	TestEqual(TEXT("Removed: no build reported"), Listener.GetNumFinished(), 0);
	TestFalse(TEXT("Removed: the worker slot is free"), Subsystem.IsBuildRunning());
	TestEqual(TEXT("Removed: nothing pending"), Subsystem.NumPendingRegions(), 0);
	TestEqual(
		TEXT("Removed: the old mesh stays alive for its holder"), Mesh->Tiles.Num(), FCustomNavTileTestEnv::NumTiles);
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Removed"),
		Subsystem.FindPath(FCustomNavPathTestEnv::MakePathRequest(Key, Tile00, Tile11)),
		ECustomNavPathStatus::MeshUnavailable);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A world origin shift drops the tile job in flight and the old-frame mesh; the rebuild uses the shifted grid
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileOriginShiftTest, "CustomNavigation.Tiles.OriginShift", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileOriginShiftTest::RunTest(const FString& Parameters)
{
	constexpr double TileOffset = FCustomNavTileTestEnv::TileSize / 2.0;
	constexpr double BoxHalfSize = 100.0;
	const FVector2D WallHalfExtent(150.0, 300.0);
	const FIntVector NewOrigin(500, 0, 0);
	/** UWorld::SetNewWorldOrigin adds (old - new) to every position. */
	const FVector Shift = -FVector(NewOrigin);
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center(600.0, -400.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("OriginShift"), TEXT("Default"));
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	const FBox Wall = Env.AddObstacle(Center + FVector(0.0, -TileOffset, 0.0), WallHalfExtent);
	const FCustomNavRegionMeshPtr First = Env.BuildRegion(Key, Center);
	if (!First.IsValid())
	{
		return false;
	}

	const FBox Edit = Env.AddObstacle(Center + FVector(-TileOffset, TileOffset, 0.0), FVector2D(BoxHalfSize));
	Subsystem.InvalidateGeometry(Edit);
	Env.Flush();
	TestTrue(TEXT("Tile (0, 1) is baking"), Subsystem.IsBuildRunning());
	FCoreDelegates::PostWorldOriginOffset.Broadcast(Env.GetWorld(), FIntVector::ZeroValue, NewOrigin);
	TestFalse(TEXT("Shifted: the old-frame mesh is withdrawn"), Subsystem.GetPublishedRegion(Key, true).IsValid());
	Env.TestDirtyTiles(TEXT("Shifted"), Key, {FIntPoint(0, 0), FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(1, 1)});
	const int32 DiscardedBefore = Subsystem.GetRegionStatus(Key).DiscardedCompletions;
	Env.RunJobs();
	TestEqual(TEXT("Shifted: the old-frame job is discarded"), Subsystem.GetRegionStatus(Key).DiscardedCompletions,
		DiscardedBefore + 1);
	TestFalse(TEXT("Shifted: nothing published from the old frame"), Subsystem.GetPublishedRegion(Key, true).IsValid());

	TestEqual(TEXT("Shifted: every tile baked"), Env.BuildUntilIdle().Jobs, FCustomNavTileTestEnv::NumTiles);
	const FCustomNavRegionMeshPtr Shifted = Subsystem.GetPublishedRegion(Key);
	if (!TestTrue(TEXT("Shifted region published"), Shifted.IsValid() && Shifted->Tiles.Num() == First->Tiles.Num()))
	{
		return false;
	}
	const FVector ShiftedCenter = Center + Shift;
	Env.TestTileLayout(TEXT("Shifted"), *Shifted, ShiftedCenter);
	for (int32 Index = 0; Index < Shifted->Tiles.Num(); ++Index)
	{
		const FCustomNavTileInfo& Before = First->Tiles[Index];
		const FCustomNavTileInfo& After = Shifted->Tiles[Index];
		TestEqual(*FString::Printf(TEXT("Shifted: tile %d keeps its coordinates"), Index), After.Coord, Before.Coord);
		TestTrue(*FString::Printf(TEXT("Shifted: tile %d core moved with the world"), Index),
			After.CoreBounds.Min.Equals(Before.CoreBounds.Min + Shift, FCustomNavTileTestEnv::CoreTolerance)
				&& After.CoreBounds.Max.Equals(Before.CoreBounds.Max + Shift, FCustomNavTileTestEnv::CoreTolerance));
	}
	const FVector Start = FCustomNavTileTestEnv::GetTileCenter(ShiftedCenter, FIntPoint(0, 0));
	const FVector Goal = FCustomNavTileTestEnv::GetTileCenter(ShiftedCenter, FIntPoint(1, 0));
	const FCustomNavPathRequest Request = FCustomNavPathTestEnv::MakePathRequest(Key, Start, Goal);
	const FCustomNavPathResult Route = Subsystem.FindPath(Request);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Shifted"), Route, Request);
	TestEqual(TEXT("Shifted: route from the new revision"), Route.Revision, Shifted->Revision);
	TestFalse(TEXT("Shifted: the route goes around the moved wall"),
		FCustomNavPathTestChecks::DoesRouteCross(
			Route.Waypoints, FCustomNavTileTestEnv::MakeRouteCheck(Wall.ShiftBy(Shift))));
	return true;
}

#endif
