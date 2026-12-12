// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationTileBuildListener.h"
#include "Tests/CustomNavigationTileBuildTimes.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Navigation/CustomNavigationHardcodedProvider.h"
#include "Navigation/CustomNavigationPathResult.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A batch that is still baking when a new edit arrives publishes once, with both edits, and never a mixture
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileSupersededTest, "CustomNavigation.Tiles.Superseded", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileSupersededTest::RunTest(const FString& Parameters)
{
	/** Tile centres are this far from the region centre along each axis [cm]. */
	constexpr double TileOffset = FCustomNavTileTestEnv::TileSize / 2.0;
	/** Route endpoints this far out, so the route has to pass a box inside the outer tile [cm]. */
	constexpr double RouteOffset = 900.0;
	constexpr double BoxHalfSize = 100.0;
	/** A post in the corner of tile (1, 1), away from both seams [cm]. */
	constexpr double LateBoxHalfSize = 80.0;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center(200.0, -300.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("Superseded"), TEXT("Default"));
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	const FCustomNavRegionMeshPtr First = Env.BuildRegion(Key, Center);
	if (!First.IsValid())
	{
		return false;
	}
	FCustomNavTileBuildListener Listener(Subsystem, Key);
	const int32 DiscardedBefore = Subsystem.GetRegionStatus(Key).DiscardedCompletions;

	// Batch 1: a box on the X seam dirties both lower tiles. Bake only tile (0, 0).
	const FBox SeamBox = Env.AddObstacle(Center + FVector(0.0, -TileOffset, 0.0), FVector2D(BoxHalfSize));
	Subsystem.InvalidateGeometry(SeamBox);
	Env.Flush();
	Env.RunJobs();
	const FCustomNavRegionStatus Halfway = Subsystem.GetRegionStatus(Key);
	TestEqual(TEXT("Halfway: still the first revision"), Halfway.PublishedRevision, First->Revision);
	TestTrue(TEXT("Halfway: the first mesh stays visible"), Subsystem.GetPublishedRegion(Key, true) == First);
	TestEqual(TEXT("Halfway: nothing finished"), Listener.GetNumFinished(), 0);
	const FVector Tile00 = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0));
	const FVector Tile10 = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 0));
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Halfway"),
		Subsystem.FindPath(FCustomNavPathTestEnv::MakePathRequest(Key, Tile00, Tile10)),
		ECustomNavPathStatus::MeshUnavailable);

	// A second edit of the baked tile supersedes its staged result before the batch publishes.
	const FBox InnerBox = Env.AddObstacle(Center + FVector(-TileOffset, -TileOffset, 0.0), FVector2D(BoxHalfSize));
	Subsystem.InvalidateGeometry(InnerBox);
	Env.TestDirtyTiles(TEXT("Superseded"), Key, {FIntPoint(0, 0), FIntPoint(1, 0)});
	TestEqual(TEXT("Superseded: the remaining batch bakes both tiles"), Env.BuildUntilIdle().Jobs, 2);
	const FCustomNavRegionMeshPtr Second = Subsystem.GetPublishedRegion(Key);
	if (!TestTrue(TEXT("Superseded batch published"), Second.IsValid()))
	{
		return false;
	}
	const FCustomNavRegionStatus Status = Subsystem.GetRegionStatus(Key);
	TestEqual(TEXT("Superseded: published once"), Listener.GetPublishedRevisions().Num(), 1);
	TestEqual(TEXT("Superseded: the latest revision"), Second->Revision, Status.DesiredRevision);
	TestEqual(TEXT("Superseded: tiles baked, the superseded one included"), Status.TilesBaked,
		FCustomNavTileTestEnv::NumTiles + 3);
	Env.TestRebuiltTiles(TEXT("Superseded"), *Second, {FIntPoint(0, 0), FIntPoint(1, 0)});
	const FVector LowStart = Center + FVector(-RouteOffset, -TileOffset, 0.0);
	const FVector LowGoal = Center + FVector(TileOffset, -TileOffset, 0.0);
	const FCustomNavPathRequest LowRequest = FCustomNavPathTestEnv::MakePathRequest(Key, LowStart, LowGoal);
	const FCustomNavPathResult LowRoute = Subsystem.FindPath(LowRequest);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Superseded"), LowRoute, LowRequest);
	TestFalse(TEXT("Superseded: avoids the seam box"),
		FCustomNavPathTestChecks::DoesRouteCross(LowRoute.Waypoints, FCustomNavTileTestEnv::MakeRouteCheck(SeamBox)));
	TestFalse(TEXT("Superseded: avoids the later box"),
		FCustomNavPathTestChecks::DoesRouteCross(LowRoute.Waypoints, FCustomNavTileTestEnv::MakeRouteCheck(InnerBox)));

	// Batch 2: an edit of another tile leaves the running job alone; an edit of the running tile cancels it.
	Listener.Reset();
	const FBox WestBox = Env.AddObstacle(Center + FVector(-TileOffset, TileOffset, 0.0), FVector2D(BoxHalfSize));
	Subsystem.InvalidateGeometry(WestBox);
	Env.Flush();
	TestTrue(TEXT("Tile (0, 1) is baking"), Subsystem.IsBuildRunning());
	const FBox EastBox = Env.AddObstacle(Center + FVector(TileOffset, TileOffset, 0.0), FVector2D(BoxHalfSize));
	Subsystem.InvalidateGeometry(EastBox);
	Env.TestDirtyTiles(TEXT("Second batch"), Key, {FIntPoint(0, 1), FIntPoint(1, 1)});
	Env.RunJobs();
	TestEqual(TEXT("An edit of another tile keeps the running result"),
		Subsystem.GetRegionStatus(Key).DiscardedCompletions, DiscardedBefore);
	Env.Flush();
	TestTrue(TEXT("Tile (1, 1) is baking"), Subsystem.IsBuildRunning());
	const FBox LateBox = Env.AddObstacle(Center + FVector(RouteOffset, RouteOffset, 0.0), FVector2D(LateBoxHalfSize));
	Subsystem.InvalidateGeometry(LateBox);
	Env.RunJobs();
	TestEqual(TEXT("An edit of the running tile drops its result"), Subsystem.GetRegionStatus(Key).DiscardedCompletions,
		DiscardedBefore + 1);
	TestEqual(TEXT("Second batch: nothing finished yet"), Listener.GetNumFinished(), 0);
	TestEqual(TEXT("Second batch: only the cancelled tile bakes again"), Env.BuildUntilIdle().Jobs, 1);
	const FCustomNavRegionMeshPtr Third = Subsystem.GetPublishedRegion(Key);
	if (!TestTrue(TEXT("Second batch published"), Third.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("Second batch: published once"), Listener.GetPublishedRevisions().Num(), 1);
	TestEqual(
		TEXT("Second batch: the latest revision"), Third->Revision, Subsystem.GetRegionStatus(Key).DesiredRevision);
	Env.TestRebuiltTiles(TEXT("Second batch"), *Third, {FIntPoint(0, 1), FIntPoint(1, 1)});
	const FVector HighStart = Center + FVector(-RouteOffset, TileOffset, 0.0);
	const FVector HighGoal = Center + FVector(RouteOffset, TileOffset, 0.0);
	const FCustomNavPathRequest HighRequest = FCustomNavPathTestEnv::MakePathRequest(Key, HighStart, HighGoal);
	const FCustomNavPathResult HighRoute = Subsystem.FindPath(HighRequest);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Second batch"), HighRoute, HighRequest);
	TestFalse(TEXT("Second batch: avoids the west box"),
		FCustomNavPathTestChecks::DoesRouteCross(HighRoute.Waypoints, FCustomNavTileTestEnv::MakeRouteCheck(WestBox)));
	TestFalse(TEXT("Second batch: avoids the east box"),
		FCustomNavPathTestChecks::DoesRouteCross(HighRoute.Waypoints, FCustomNavTileTestEnv::MakeRouteCheck(EastBox)));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A tile that fails after another tile of its batch succeeded discards the batch; a retry publishes it whole
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileFailedBatchTest, "CustomNavigation.Tiles.FailedBatch", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileFailedBatchTest::RunTest(const FString& Parameters)
{
	constexpr double TileOffset = FCustomNavTileTestEnv::TileSize / 2.0;
	constexpr double BoxHalfSize = 100.0;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center(-100.0, 400.0, 30.0);
	const FCustomNavRegionKey Key(TEXT("FailedBatch"), TEXT("Default"));
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	const FCustomNavRegionMeshPtr First = Env.BuildRegion(Key, Center);
	if (!First.IsValid())
	{
		return false;
	}
	const FCustomNavTileBuildListener Listener(Subsystem, Key);
	const FBox SeamBox = Env.AddObstacle(Center + FVector(0.0, -TileOffset, 0.0), FVector2D(BoxHalfSize));
	Subsystem.InvalidateGeometry(SeamBox);
	Env.Flush();
	Env.RunJobs();

	// Tile (1, 0) fails to collect after tile (0, 0) was baked and staged.
	Env.GetProvider().SetFailCollection(true);
	const int32 JobsBefore = Subsystem.GetLaunchedJobCount();
	Env.Flush();
	TestEqual(TEXT("The failing tile launches no job"), Subsystem.GetLaunchedJobCount(), JobsBefore);
	const FCustomNavRegionStatus Failed = Subsystem.GetRegionStatus(Key);
	TestEqual(TEXT("Failed: outcome"), Failed.LastOutcome, ECustomNavBuildStatus::CollectionFailed);
	TestEqual(TEXT("Failed: state"), Failed.State, ECustomNavRegionState::Failed);
	TestTrue(*FString::Printf(TEXT("Failed: names the tile (%s)"), *Failed.LastDiagnostics.ToString()),
		Failed.LastDiagnostics.Contains(ECustomNavDiagnosticCode::TileBuildFailed));
	TestEqual(TEXT("Failed: still the first revision"), Failed.PublishedRevision, First->Revision);
	TestTrue(TEXT("Failed: the first mesh is stale"), Failed.bPublishedIsStale);
	TestTrue(TEXT("Failed: the first mesh stays visible"), Subsystem.GetPublishedRegion(Key, true) == First);
	Env.TestDirtyTiles(TEXT("Failed"), Key, {FIntPoint(0, 0), FIntPoint(1, 0)});
	TestEqual(TEXT("Failed: reported once"), Listener.GetNumFinished(), 1);
	TestEqual(TEXT("Failed: nothing published"), Listener.GetPublishedRevisions().Num(), 0);
	const FVector Tile00 = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0));
	const FVector Tile10 = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 0));
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Failed"),
		Subsystem.FindPath(FCustomNavPathTestEnv::MakePathRequest(Key, Tile00, Tile10)),
		ECustomNavPathStatus::MeshUnavailable);
	TestEqual(TEXT("Failed: no build until a retry"), Env.BuildUntilIdle().Jobs, 0);

	// The retry rebakes the tiles of the failed batch, the discarded tile (0, 0) included.
	Env.GetProvider().SetFailCollection(false);
	TestTrue(TEXT("Retry accepted"), Env.RequestRegion(Key, Center) > 0);
	TestEqual(TEXT("Retry: both tiles baked"), Env.BuildUntilIdle().Jobs, 2);
	const FCustomNavRegionStatus Retried = Subsystem.GetRegionStatus(Key);
	const FCustomNavRegionMeshPtr Second = Subsystem.GetPublishedRegion(Key);
	if (!TestTrue(TEXT("Retry published"), Second.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("Retry: outcome"), Retried.LastOutcome, ECustomNavBuildStatus::Success);
	TestEqual(TEXT("Retry: state"), Retried.State, ECustomNavRegionState::Ready);
	TestEqual(TEXT("Retry: no dirty tiles"), Retried.DirtyTiles.Num(), 0);
	TestEqual(TEXT("Retry: published the latest revision"), Second->Revision, Retried.DesiredRevision);
	Env.TestRebuiltTiles(TEXT("Retry"), *Second, {FIntPoint(0, 0), FIntPoint(1, 0)});
	Env.TestTileLayout(TEXT("Retry"), *Second, Center);
	Env.TestRouteBothWays(TEXT("Retry"), Key, Tile00, Tile10);
	return true;
}

#endif
