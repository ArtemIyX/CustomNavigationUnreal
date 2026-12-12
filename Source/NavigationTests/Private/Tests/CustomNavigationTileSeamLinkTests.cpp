// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationSeamLinkChecker.h"
#include "Tests/CustomNavigationTileSeamTerrain.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Geometry/CustomNavigationHardcodedProvider.h"
#include "Data/Struct/CustomNavigationPathResult.h"
#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// One long edge on a seam is linked to every polygon on the other side, however many there are
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileSeamManyLinksTest, "CustomNavigation.Tiles.SeamManyLinks", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileSeamManyLinksTest::RunTest(const FString& Parameters)
{
	constexpr int32 NumStrips = 10;
	constexpr double StripWidth = FCustomNavTileTestEnv::TileSize / NumStrips;
	constexpr double HalfTile = 0.5 * FCustomNavTileTestEnv::TileSize;
	/** Longest bend of a straight route; portal limits are stored in 1/255 of the edge [cm]. */
	constexpr double MaxDetour = 1.0;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavTileSeamTerrain::AddStrips(Env.GetProvider(), NumStrips);
	const FCustomNavRegionKey Key(TEXT("SeamManyLinks"), TEXT("Default"));
	const FCustomNavRegionMeshPtr Mesh = Env.BuildRegion(Key, FVector::ZeroVector);
	if (!Mesh.IsValid())
	{
		return false;
	}
	const FIntPoint StripTile(0, 0);
	const FIntPoint PlainTile(1, 0);
	FCustomNavSeamLinkChecker::TestLinksBothWays(*this, TEXT("Strips"), *Mesh);
	TestTrue(TEXT("Every strip is linked to the plain tile"),
		FCustomNavSeamLinkChecker::CountLinks(*Mesh, StripTile, PlainTile) >= NumStrips);
	TestTrue(TEXT("The plain tile is linked to every strip"),
		FCustomNavSeamLinkChecker::CountLinks(*Mesh, PlainTile, StripTile) >= NumStrips);

	for (int32 Strip = 0; Strip < NumStrips; ++Strip)
	{
		const double RouteY = StripWidth * (Strip + 0.5) - FCustomNavTileTestEnv::TileSize;
		const FVector OnStrip(-HalfTile, RouteY, 0.0);
		const FVector OnPlain(HalfTile, RouteY, 0.0);
		for (const bool bToStrip : {false, true})
		{
			const FString What = FString::Printf(TEXT("Strip %d, %s"), Strip, bToStrip ? TEXT("to") : TEXT("from"));
			const FCustomNavPathRequest Request =
				FCustomNavPathTestEnv::MakePathRequest(Key, bToStrip ? OnPlain : OnStrip, bToStrip ? OnStrip : OnPlain);
			const FCustomNavPathResult Result = Env.GetSubsystem().FindPath(Request);
			FCustomNavPathTestChecks::TestCompleteRoute(*this, What, Result, Request);
			const double Length = FCustomNavPathTestChecks::ComputeLength(Result.Waypoints);
			TestTrue(*FString::Printf(TEXT("%s: route of %.1f cm is straight"), *What, Length),
				Length <= FCustomNavTileTestEnv::TileSize + MaxDetour);
		}
	}
	return true;
}

#endif
