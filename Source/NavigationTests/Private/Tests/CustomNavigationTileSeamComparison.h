// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/CustomNavigationTypes.h"
#include "Data/Enums/CustomNavigationPathStatus.h"
#include "Tests/CustomNavigationTileTestEnv.h"

#if WITH_DEV_AUTOMATION_TESTS

class FAutomationTestBase;
struct FCustomNavPathResult;

/**
 * Builds the same terrain as a tiled and as a single region, so a test can expect the tile seams not to change which
 * surfaces connect. Radius 0 and no ledge filter: with the defaults a step is cut out of the mesh on both sides before
 * the tiles are linked, and only the linking is compared here.
 */
class FCustomNavTileSeamComparison
{
public:
	static constexpr float AgentMaxClimb = 40.f;

	FCustomNavTileSeamComparison(FAutomationTestBase& InTest, const FString& InName);

	[[nodiscard]] bool Init();
	/** The world to add the terrain to, before Build. */
	[[nodiscard]] const FCustomNavTileTestEnv& GetEnv() const;
	/** Builds both regions around the world origin. Reports failures to the test. */
	[[nodiscard]] bool Build() const;
	/** Expects the status from A to B and back, in both regions. */
	void TestStatus(const FVector& A, const FVector& B, ECustomNavPathStatus Expected) const;
	/** Expects complete routes between A and B in both regions and both directions that cross X = 0 within Range of Y. */
	void TestSeamCrossing(const FVector& A, const FVector& B, const FDoubleInterval& Range) const;

private:
	[[nodiscard]] static FCustomNavRegionKey MakeKey(bool bTiled);
	[[nodiscard]] FString Describe(bool bTiled, const FVector& Start, const FVector& Goal) const;
	[[nodiscard]] FCustomNavPathResult FindPath(bool bTiled, const FVector& Start, const FVector& Goal) const;
	void TestRouteStatus(bool bTiled, const FVector& Start, const FVector& Goal, ECustomNavPathStatus Expected) const;
	void TestRouteCrossing(bool bTiled, const FVector& Start, const FVector& Goal, const FDoubleInterval& Range) const;
	/** Y of every point where the route crosses X = 0. */
	[[nodiscard]] static TArray<double> FindCrossings(const TArray<FVector>& Waypoints);

	FAutomationTestBase& Test;
	FString Name;
	FCustomNavTileTestEnv Env;
};

#endif
