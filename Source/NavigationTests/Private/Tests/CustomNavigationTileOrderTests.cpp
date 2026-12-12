// Created by Stalker7274

#include "Tests/CustomNavigationTileBuildTimes.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// The longest unchanged tile bakes first, and a tile that lost its result to a change goes last
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileOrderTest, "CustomNavigation.Tiles.BakeOrder", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileOrderTest::RunTest(const FString& Parameters)
{
	constexpr double EditHalfSize = 50.0;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center(0.0, -800.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("BakeOrder"), TEXT("Default"));
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	if (!Env.BuildRegion(Key, Center).IsValid())
	{
		return false;
	}
	const FVector Extent(EditHalfSize);
	const FVector FirstCenter = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0));
	const FVector LastCenter = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 1));
	const FBox FirstTile(FirstCenter - Extent, FirstCenter + Extent);
	const FBox LastTile(LastCenter - Extent, LastCenter + Extent);
	const int32 DiscardedBefore = Subsystem.GetRegionStatus(Key).DiscardedCompletions;

	// A change drops the running result only if it touches the tile being baked, which tells the two apart.
	Subsystem.InvalidateGeometry(LastTile);
	Subsystem.InvalidateGeometry(FirstTile);
	Env.Flush();
	Subsystem.InvalidateGeometry(FirstTile);
	Env.RunJobs();
	TestEqual(TEXT("The tile changed earlier bakes first, against the grid order"),
		Subsystem.GetRegionStatus(Key).DiscardedCompletions, DiscardedBefore);
	TestEqual(TEXT("The other tile completes the batch"), Env.BuildUntilIdle().Jobs, 1);
	TestTrue(TEXT("Published"), Subsystem.GetPublishedRegion(Key).IsValid());

	Subsystem.InvalidateGeometry(FirstTile);
	Subsystem.InvalidateGeometry(LastTile);
	Env.Flush();
	Subsystem.InvalidateGeometry(FirstTile);
	Subsystem.InvalidateGeometry(LastTile);
	Env.RunJobs();
	TestEqual(TEXT("The first tile lost its result"), Subsystem.GetRegionStatus(Key).DiscardedCompletions,
		DiscardedBefore + 1);
	Env.Flush();
	Subsystem.InvalidateGeometry(FirstTile);
	Env.RunJobs();
	TestEqual(TEXT("The other tile goes next, although it changed later"),
		Subsystem.GetRegionStatus(Key).DiscardedCompletions, DiscardedBefore + 1);
	TestEqual(TEXT("The interrupted tile completes the batch"), Env.BuildUntilIdle().Jobs, 1);
	TestTrue(TEXT("Published again"), Subsystem.GetPublishedRegion(Key).IsValid());
	return true;
}

#endif
