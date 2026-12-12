// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationPathStatus.h"

#if WITH_DEV_AUTOMATION_TESTS

class FAutomationTestBase;
struct FCustomNavPathRequest;
struct FCustomNavPathResult;

/** Shared assertions for path query tests. */
class FCustomNavPathTestChecks
{
public:
	/** Projection keeps the requested XY of an endpoint that lies over the navmesh [cm]. */
	static constexpr double EndpointToleranceXY = 1.0;
	/** A projected point is at most this far above or below the floor it was projected on [cm]. */
	static constexpr double SurfaceToleranceZ = 30.0;

	/** True if a segment between two consecutive waypoints touches Box. */
	[[nodiscard]] static bool DoesRouteCross(const TArray<FVector>& Waypoints, const FBox& Box);
	[[nodiscard]] static bool IsNearXY(const FVector& Actual, const FVector& Expected);
	[[nodiscard]] static double ComputeLength(const TArray<FVector>& Waypoints);
	/** Expects the status, no waypoints and, for failures before a mesh was found, no revision. */
	static void TestFailure(FAutomationTestBase& Test, const FString& What, const FCustomNavPathResult& Result,
		ECustomNavPathStatus Expected);
	/** Expects a complete route that starts at the requested start and ends at the requested goal. */
	static void TestCompleteRoute(FAutomationTestBase& Test, const FString& What, const FCustomNavPathResult& Result,
		const FCustomNavPathRequest& Request);
};

#endif
