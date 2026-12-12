// Created by Stalker7274

#include "Tests/CustomNavigationTileChurnEdit.h"
#include "Tests/CustomNavigationTileChurnReport.h"
#include "Tests/CustomNavigationTileChurnSimulation.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A tiled region whose geometry never stops changing still publishes about every MaxLatencySeconds
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavTileChurnTest, "CustomNavigation.Tiles.Churn", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileChurnTest::RunTest(const FString& Parameters)
{
	constexpr double ChurnSeconds = 10.0;
	constexpr double QuietSeconds = 2.0;
	/** The default MaxLatencySeconds plus the frames that bake the region's four tiles [s]. */
	constexpr double MaxGapSeconds = 1.25;
	constexpr int32 MinPublished = 8;
	constexpr double EditHalfSize = 50.0;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center(500.0, -200.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("Churn"), TEXT("Default"));
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	if (!Env.BuildRegion(Key, Center).IsValid())
	{
		return false;
	}

	const FVector Extent(EditHalfSize);
	const FVector Interior = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0));
	const FVector Seam(Center.X, Interior.Y, Center.Z);
	// Every 8 and 10 frames is 133 and 167 ms: longer than the debounce, too short to bake every edited tile in between.
	const TArray<FCustomNavTileChurnEdit> Edits = {
		{TEXT("One tile, every frame"), FBox(Interior - Extent, Interior + Extent), 1},
		{TEXT("Corner, every frame"), FBox(Center - Extent, Center + Extent), 1},
		{TEXT("Seam, every 133 ms"), FBox(Seam - Extent, Seam + Extent), 8},
		{TEXT("Corner, every 167 ms"), FBox(Center - Extent, Center + Extent), 10},
	};
	FCustomNavTileChurnSimulation Simulation(Env, Key);
	for (const FCustomNavTileChurnEdit& Edit : Edits)
	{
		const FCustomNavTileChurnReport Report = Simulation.Run(ChurnSeconds, Edit);
		AddInfo(FString::Printf(TEXT("%s: %d meshes in %.0f s, longest gap %.2f s, %d jobs"), *Edit.Name,
			Report.NumPublished, ChurnSeconds, Report.LongestGap, Report.NumJobs));
		TestTrue(*FString::Printf(TEXT("%s: %d meshes published"), *Edit.Name, Report.NumPublished),
			Report.NumPublished >= MinPublished);
		TestTrue(*FString::Printf(TEXT("%s: longest gap %.2f s"), *Edit.Name, Report.LongestGap),
			Report.LongestGap <= MaxGapSeconds);
		if (Edit.FramePeriod == 1)
		{
			// Rarer changes may leave enough time for a current mesh.
			const FCustomNavRegionStatus Churning = Subsystem.GetRegionStatus(Key);
			TestTrue(*FString::Printf(TEXT("%s: the latest mesh is stale"), *Edit.Name), Churning.bPublishedIsStale);
			TestTrue(*FString::Printf(TEXT("%s: stale publication reported"), *Edit.Name),
				Churning.LastDiagnostics.Contains(ECustomNavDiagnosticCode::PublishedUnderChurn));
		}

		Simulation.RunQuiet(QuietSeconds);
		const FCustomNavRegionStatus Settled = Subsystem.GetRegionStatus(Key);
		TestEqual(*FString::Printf(TEXT("%s: ready once the changes stop"), *Edit.Name), Settled.State,
			ECustomNavRegionState::Ready);
		TestTrue(*FString::Printf(TEXT("%s: current mesh"), *Edit.Name), Subsystem.GetPublishedRegion(Key).IsValid());
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Constant changes of one tile do not hold up the first build of the others
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileChurnFirstBuildTest, "CustomNavigation.Tiles.ChurnFirstBuild", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileChurnFirstBuildTest::RunTest(const FString& Parameters)
{
	constexpr int32 TilesPerAxis = 8;
	constexpr double RegionHalfSize = TilesPerAxis * FCustomNavTileTestEnv::TileSize / 2.0;
	/** The default MaxLatencySeconds plus one frame per tile, with some slack for the edited tile [s]. */
	constexpr double MaxFirstBuildSeconds = 2.5;
	constexpr double EditHalfSize = 50.0;
	const FVector Center(-400.0, 300.0, 0.0);
	const FVector RegionMin = Center - FVector(RegionHalfSize, RegionHalfSize, 0.0);
	const FVector Extent(EditHalfSize);
	// The first and the last tile in grid order.
	for (const int32 Tile : {0, TilesPerAxis - 1})
	{
		FCustomNavTileTestEnv Env(*this);
		if (!Env.Init())
		{
			return false;
		}
		Env.AddFloor(Center, RegionHalfSize);
		FCustomNavRegionRequest Request;
		Request.Key = FCustomNavRegionKey(TEXT("ChurnFirstBuild"), TEXT("Default"));
		Request.WorldBounds = FBox(RegionMin + FVector(0.0, 0.0, FCustomNavTileTestEnv::RegionMinZ),
			Center + FVector(RegionHalfSize, RegionHalfSize, FCustomNavTileTestEnv::RegionMaxZ));
		Request.Settings = FCustomNavTileTestEnv::MakeSettings(true);
		FCustomNavTileChurnSimulation Simulation(Env, Request.Key);
		TestTrue(TEXT("Request accepted"), Env.GetSubsystem().RequestRegionBuild(Request) > 0);

		const double Offset = (Tile + 0.5) * FCustomNavTileTestEnv::TileSize;
		const FVector TileCenter = RegionMin + FVector(Offset, Offset, 0.0);
		FCustomNavTileChurnEdit Edit;
		Edit.Name = FString::Printf(TEXT("Tile (%d, %d) changes every frame"), Tile, Tile);
		Edit.Bounds = FBox(TileCenter - Extent, TileCenter + Extent);
		Edit.FramePeriod = 1;
		const FCustomNavTileChurnReport Report = Simulation.Run(MaxFirstBuildSeconds, Edit);
		AddInfo(FString::Printf(TEXT("%s: longest gap %.2f s"), *Edit.Name, Report.LongestGap));
		TestTrue(*FString::Printf(TEXT("%s: the first mesh is published (%d tiles baked)"), *Edit.Name,
					 Env.GetSubsystem().GetRegionStatus(Request.Key).TilesBaked),
			Report.NumPublished > 0);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// With bPublishStaleUnderChurn off only current meshes are published, and hopeless rebuilds keep the latency pace
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileChurnCurrentOnlyTest, "CustomNavigation.Tiles.ChurnCurrentOnly", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileChurnCurrentOnlyTest::RunTest(const FString& Parameters)
{
	constexpr double ChurnSeconds = 10.0;
	constexpr double QuietSeconds = 2.0;
	/** One attempt per MaxLatencySeconds, with some slack. */
	constexpr int32 MaxJobs = 12;
	constexpr double EditHalfSize = 50.0;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center(0.0, 900.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("ChurnCurrentOnly"), TEXT("Default"));
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	if (!Env.BuildRegion(Key, Center).IsValid())
	{
		return false;
	}
	FCustomNavTileChurnSimulation Simulation(Env, Key);
	FCustomNavSchedulingPolicy Policy;
	Policy.bPublishStaleUnderChurn = false;
	Subsystem.SetSchedulingPolicy(Policy);

	const FVector Interior = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 0));
	FCustomNavTileChurnEdit Edit;
	Edit.Bounds = FBox(Interior - FVector(EditHalfSize), Interior + FVector(EditHalfSize));
	Edit.FramePeriod = 1;
	const FCustomNavTileChurnReport Report = Simulation.Run(ChurnSeconds, Edit);
	TestEqual(TEXT("No stale mesh published"), Report.NumPublished, 0);
	TestTrue(*FString::Printf(TEXT("%d jobs launched"), Report.NumJobs), Report.NumJobs <= MaxJobs);

	Simulation.RunQuiet(QuietSeconds);
	TestTrue(TEXT("Current mesh once the changes stop"), Subsystem.GetPublishedRegion(Key).IsValid());
	return true;
}

#endif
