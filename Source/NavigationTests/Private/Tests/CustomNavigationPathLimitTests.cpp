// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationPathTestEnv.h"
#include "Navigation/CustomNavigationHardcodedProvider.h"
#include "Navigation/CustomNavigationPathResult.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Disconnected surfaces: a partial route that ends on the reachable surface
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPathPartialTest, "CustomNavigation.Path.Partial", FCustomNavPathTestEnv::Flags)

bool FCustomNavPathPartialTest::RunTest(const FString& Parameters)
{
	/** Two floors side by side with a gap between them that no agent crosses. */
	constexpr double FloorOffsetX = 500.0;
	constexpr double FloorHalfSize = 400.0;
	constexpr double EndpointX = 700.0;
	/** The route stops at the edge of the start floor facing the goal, within agent radius plus simplification. */
	constexpr double EdgeTolerance = 100.0;
	FCustomNavPathTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("Islands"), TEXT("Default"));
	Env.GetProvider().AddPlane(Center - FVector(FloorOffsetX, 0.0, 0.0), FVector2D(FloorHalfSize));
	Env.GetProvider().AddPlane(Center + FVector(FloorOffsetX, 0.0, 0.0), FVector2D(FloorHalfSize));
	if (!Env.BuildRegion(Key, Center, FCustomNavBuildSettings()))
	{
		return false;
	}
	const FCustomNavRegionMeshPtr Mesh = Env.GetSubsystem().GetPublishedRegion(Key);
	const FCustomNavPathRequest Request = FCustomNavPathTestEnv::MakePathRequest(
		Key, Center - FVector(EndpointX, 0.0, 0.0), Center + FVector(EndpointX, 0.0, 0.0));
	const FCustomNavPathResult Result = Env.GetSubsystem().FindPath(Request);

	TestEqual(TEXT("Partial"), Result.Status, ECustomNavPathStatus::Partial);
	TestTrue(TEXT("A partial route is a route"), Result.HasRoute());
	TestEqual(TEXT("Revision of the queried mesh"), Result.Revision, Mesh->Revision);
	if (!TestTrue(TEXT("Waypoints"), Result.Waypoints.Num() >= 2))
	{
		return true;
	}
	TestTrue(TEXT("Starts at the start"), FCustomNavPathTestChecks::IsNearXY(Result.Waypoints[0], Request.Start));
	const double StartFloorEdgeX = Center.X - FloorOffsetX + FloorHalfSize;
	for (const FVector& Waypoint : Result.Waypoints)
	{
		TestTrue(
			FString::Printf(TEXT("%s stays on the start floor"), *Waypoint.ToString()), Waypoint.X <= StartFloorEdgeX);
	}
	const FVector& End = Result.Waypoints.Last();
	TestTrue(FString::Printf(TEXT("Ends at the start floor edge facing the goal (got %s)"), *End.ToString()),
		End.X >= StartFloorEdgeX - EdgeTolerance);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Exhausted search nodes or buffers are reported as explicit failures
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavPathLimitsTest, "CustomNavigation.Path.Limits", FCustomNavPathTestEnv::Flags)

bool FCustomNavPathLimitsTest::RunTest(const FString& Parameters)
{
	/** Shorter than any corridor that has to go around the block. */
	constexpr int32 SinglePolygon = 1;
	/** Goal in the corner diagonally opposite the start, past the obstacles of the default scene. */
	constexpr double FarCornerScale = 0.85;
	FCustomNavPathTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("Limits"), TEXT("Default"));
	Env.AddDefaultScene(Center);
	if (!Env.BuildRegion(Key, Center, FCustomNavBuildSettings()))
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const uint64 Revision = Subsystem.GetPublishedRegion(Key)->Revision;
	const FCustomNavPathRequest Unlimited = FCustomNavPathTestEnv::MakePathRequest(
		Key, FCustomNavPathTestEnv::GetDefaultSceneStart(Center), FCustomNavPathTestEnv::GetDefaultSceneGoal(Center));
	const FCustomNavPathResult Complete = Subsystem.FindPath(Unlimited);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Default limits"), Complete, Unlimited);
	const int32 NumWaypoints = Complete.Waypoints.Num();

	// Running out of nodes after reaching the goal keeps the route, so the search has to need more polygons than nodes.
	// The queries above used the default node limit, so this also checks that a smaller limit is honoured afterwards.
	const double FarCorner = FarCornerScale * FCustomNavPathTestEnv::SceneHalfSize;
	FCustomNavPathRequest Request = FCustomNavPathTestEnv::MakePathRequest(
		Key, FCustomNavPathTestEnv::GetDefaultSceneStart(Center), Center + FVector(FarCorner, FarCorner, 0.0));
	Request.Limits.MaxCorridorPolygons = FCustomNavPathLimits::MinSearchNodes;
	FCustomNavPathResult Result = Subsystem.FindPath(Request);
	TestEqual(TEXT("Long route crosses more polygons than the smallest node pool"), Result.Status,
		ECustomNavPathStatus::QueryLimitExceeded);
	Request.Limits = FCustomNavPathLimits();
	Request.Limits.MaxSearchNodes = FCustomNavPathLimits::MinSearchNodes;
	Result = Subsystem.FindPath(Request);
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Out of search nodes"), Result, ECustomNavPathStatus::QueryLimitExceeded);
	TestEqual(TEXT("Out of search nodes: revision"), Result.Revision, Revision);

	Request = Unlimited;
	Request.Limits.MaxCorridorPolygons = SinglePolygon;
	Result = Subsystem.FindPath(Request);
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Corridor buffer too small"), Result, ECustomNavPathStatus::QueryLimitExceeded);

	Request = Unlimited;
	Request.Limits.MaxWaypoints = NumWaypoints - 1;
	Result = Subsystem.FindPath(Request);
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Waypoint buffer too small"), Result, ECustomNavPathStatus::QueryLimitExceeded);

	// A buffer that holds exactly the route is enough.
	Request.Limits.MaxWaypoints = NumWaypoints;
	Result = Subsystem.FindPath(Request);
	TestEqual(TEXT("Exact waypoint buffer: complete"), Result.Status, ECustomNavPathStatus::Complete);
	TestEqual(TEXT("Exact waypoint buffer: same route"), Result.Waypoints.Num(), NumWaypoints);
	return true;
}

#endif
