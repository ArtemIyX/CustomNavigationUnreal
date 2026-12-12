// Created by Stalker7274

#include "Tests/CustomNavigationTileBaseline.h"
#include "Tests/CustomNavigationTileBaselineSample.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// The same scene built as one region and as tiles: equivalent navigation, and the timings of both in the test log
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileBaselineTest, "CustomNavigation.Tiles.Baseline", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileBaselineTest::RunTest(const FString& Parameters)
{
	/** Tiles change where contours are split, so routes and areas match only approximately. */
	constexpr double RelativeTolerance = 0.1;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FCustomNavTileBaseline Baseline(*this, Env, FVector::ZeroVector);
	const FCustomNavTileBaselineSample Single =
		Baseline.Measure(FCustomNavRegionKey(TEXT("BaselineSingle"), TEXT("Default")), false);
	const FCustomNavTileBaselineSample Tiled =
		Baseline.Measure(FCustomNavRegionKey(TEXT("BaselineTiled"), TEXT("Default")), true);
	Baseline.Report(TEXT("Single region"), Single);
	Baseline.Report(TEXT("Tiled"), Tiled);
	if (!Single.Mesh.IsValid() || !Tiled.Mesh.IsValid())
	{
		return false;
	}

	TestEqual(TEXT("Single region: the edit rebuilds the region"), Single.Edit.Jobs, 1);
	TestEqual(TEXT("Tiled: the first build bakes every tile"), Tiled.Build.Jobs, FCustomNavTileTestEnv::NumTiles);
	TestEqual(TEXT("Tiled: the edit bakes one tile"), Tiled.Edit.Jobs, 1);
	Env.TestRebuiltTiles(TEXT("Tiled edit"), *Tiled.Mesh, {FIntPoint(1, 1)});
	TestTrue(*FString::Printf(
				 TEXT("Route lengths match (single %.0f cm, tiled %.0f cm)"), Single.RouteLength, Tiled.RouteLength),
		FMath::IsNearlyEqual(Tiled.RouteLength, Single.RouteLength, Single.RouteLength * RelativeTolerance));
	const double SingleArea = Single.Mesh->ComputeProjectedArea();
	const double TiledArea = Tiled.Mesh->ComputeProjectedArea();
	TestTrue(*FString::Printf(TEXT("Walkable areas match (single %.0f cm^2, tiled %.0f cm^2)"), SingleArea, TiledArea),
		FMath::IsNearlyEqual(TiledArea, SingleArea, SingleArea * RelativeTolerance));
	return true;
}

#endif
