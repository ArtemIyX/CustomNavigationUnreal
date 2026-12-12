// Created by Stalker7274

#include "Tests/CustomNavigationTileSeamComparison.h"
#include "Tests/CustomNavigationTileSeamTerrain.h"
#include "Geometry/CustomNavigationHardcodedProvider.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A step along a seam connects the tiles exactly when the agent can climb it, as it does inside one region
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileSeamClimbTest, "CustomNavigation.Tiles.SeamClimb", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileSeamClimbTest::RunTest(const FString& Parameters)
{
	/** Above AgentMaxClimb but below twice as much, which is what Detour alone accepts between tiles [cm]. */
	constexpr double BlockedStep = 70.0;
	constexpr double ClimbableStep = 30.0;
	constexpr double HalfTile = 0.5 * FCustomNavTileTestEnv::TileSize;
	const TArray<FVector> SeamNormals = {FVector::ForwardVector, FVector::RightVector};
	for (const FVector& Normal : SeamNormals)
	{
		for (const double Step : {BlockedStep, -BlockedStep, ClimbableStep, -ClimbableStep})
		{
			const FString Name = FString::Printf(TEXT("Step %.0f along %s"), Step, *Normal.ToCompactString());
			FCustomNavTileSeamComparison Comparison(*this, Name);
			if (!Comparison.Init())
			{
				return false;
			}
			FCustomNavTileSeamTerrain::AddStep(Comparison.GetEnv().GetProvider(), Normal, Step);
			if (!Comparison.Build())
			{
				return false;
			}
			const bool bIsClimbable = FMath::Abs(Step) <= FCustomNavTileSeamComparison::AgentMaxClimb;
			// Away from the other seam, whose tiles meet in the middle of the region.
			const FVector Side = FVector(Normal.Y, Normal.X, 0.0) * HalfTile;
			Comparison.TestStatus(Side - Normal * HalfTile, Side + Normal * HalfTile + FVector(0.0, 0.0, Step),
				bIsClimbable ? ECustomNavPathStatus::Complete : ECustomNavPathStatus::Partial);
		}
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A ramp that rises along the seam is entered from the floor beside it only where the agent can climb onto it
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileSeamRampTest, "CustomNavigation.Tiles.SeamRamp", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileSeamRampTest::RunTest(const FString& Parameters)
{
	constexpr double HalfTile = 0.5 * FCustomNavTileTestEnv::TileSize;
	constexpr double RampRise = 480.0;
	constexpr double RegionSize = 2.0 * FCustomNavTileTestEnv::TileSize;
	/** Heights are stored in whole cells, so a step may be one cell higher than it looks to Recast. */
	const double MaxStep = FCustomNavTileSeamComparison::AgentMaxClimb + FCustomNavBuildSettings().CellHeight;
	const double MaxCrossingY = MaxStep * RegionSize / RampRise - FCustomNavTileTestEnv::TileSize;
	FCustomNavTileSeamComparison Comparison(*this, TEXT("Ramp"));
	if (!Comparison.Init())
	{
		return false;
	}
	FCustomNavTileSeamTerrain::AddFloorBesideRamp(Comparison.GetEnv().GetProvider(), RampRise);
	if (!Comparison.Build())
	{
		return false;
	}
	const FVector Floor(-HalfTile, HalfTile, 0.0);
	const FVector Ramp(HalfTile, HalfTile, RampRise * (HalfTile + FCustomNavTileTestEnv::TileSize) / RegionSize);
	Comparison.TestSeamCrossing(Floor, Ramp, FDoubleInterval(-FCustomNavTileTestEnv::TileSize, MaxCrossingY));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Hills that continue across the seam stay connected along its whole length
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileSeamHillsTest, "CustomNavigation.Tiles.SeamHills", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileSeamHillsTest::RunTest(const FString& Parameters)
{
	constexpr double HalfTile = 0.5 * FCustomNavTileTestEnv::TileSize;
	constexpr double RouteSpacing = 200.0;
	constexpr double LastRouteY = 1100.0;
	/** Portal limits are stored in 1/255 of the edge, so a straight route may bend by a few centimetres. */
	constexpr double MaxBend = FCustomNavTileTestEnv::CellSize;
	FCustomNavTileSeamComparison Comparison(*this, TEXT("Hills"));
	if (!Comparison.Init())
	{
		return false;
	}
	FCustomNavTileSeamTerrain::AddHills(Comparison.GetEnv().GetProvider());
	if (!Comparison.Build())
	{
		return false;
	}
	for (double RouteY = -LastRouteY; RouteY <= LastRouteY; RouteY += RouteSpacing)
	{
		const double Height = FCustomNavTileSeamTerrain::GetHillHeight(RouteY);
		Comparison.TestSeamCrossing(FVector(-HalfTile, RouteY, Height), FVector(HalfTile, RouteY, Height),
			FDoubleInterval(RouteY - MaxBend, RouteY + MaxBend));
	}
	return true;
}

#endif
