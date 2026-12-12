// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

class FAutomationTestBase;
class FCustomNavTileTestEnv;
struct FCustomNavRegionKey;
struct FCustomNavRegionMesh;
struct FCustomNavTileBaselineSample;

/**
 * Builds the default test scene as one region or as 2 x 2 tiles with the same bounds and resolution, edits it once and
 * reports where the time went, so the two modes can be compared on the same fixture.
 */
class FCustomNavTileBaseline
{
public:
	/** The edit: a box inside tile (1, 1), clear of the scene's blocks and of both seams' padded inputs [cm]. */
	static constexpr double EditOffset = 700.0;
	static constexpr double EditHalfSize = 100.0;

	FCustomNavTileBaseline(FAutomationTestBase& InTest, const FCustomNavTileTestEnv& InEnv, const FVector& InCenter);

	/** Builds the scene in one mode, applies the edit, queries the route and removes the region again. */
	[[nodiscard]] FCustomNavTileBaselineSample Measure(const FCustomNavRegionKey& Key, bool bTiled) const;
	/** Logs the timings and sizes of a sample as test info. */
	void Report(const FString& Name, const FCustomNavTileBaselineSample& Sample) const;

private:
	[[nodiscard]] double MeasureRoute(const FCustomNavRegionKey& Key) const;
	[[nodiscard]] static double ComputeLength(const TArray<FVector>& Waypoints);
	[[nodiscard]] static FString FormatStages(const FCustomNavRegionMesh& Mesh);
	[[nodiscard]] static FString FormatRebuiltTiles(const FCustomNavRegionMesh& Mesh);

	FAutomationTestBase& Test;
	const FCustomNavTileTestEnv& Env;
	FVector Center;
};

#endif
