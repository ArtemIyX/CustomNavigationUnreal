// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationPathTestEnv.h"
#include "Navigation/CustomNavigationHardcodedProvider.h"
#include "Navigation/CustomNavigationPathResult.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Misc/AutomationTest.h"
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A route over provider geometry goes around an obstacle
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavPathRouteTest, "CustomNavigation.Path.Route", FCustomNavPathTestEnv::Flags)

bool FCustomNavPathRouteTest::RunTest(const FString& Parameters)
{
	constexpr int32 MinTurningWaypoints = 3;
	FCustomNavPathTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("Route"), TEXT("Default"));
	Env.AddDefaultScene(Center);
	if (!Env.BuildRegion(Key, Center, FCustomNavBuildSettings()))
	{
		return false;
	}
	const FCustomNavRegionMeshPtr Mesh = Env.GetSubsystem().GetPublishedRegion(Key);
	TestTrue(TEXT("Published region carries a Detour navmesh"), Mesh->DetourMesh.IsValid());

	const FCustomNavPathRequest Request = FCustomNavPathTestEnv::MakePathRequest(
		Key, FCustomNavPathTestEnv::GetDefaultSceneStart(Center), FCustomNavPathTestEnv::GetDefaultSceneGoal(Center));
	const FBox Blocker = FCustomNavPathTestEnv::GetDefaultSceneBlocker(Center);
	const TArray<FVector> DirectLine = {Request.Start, Request.Goal};
	TestTrue(TEXT("The direct line crosses the block"), FCustomNavPathTestChecks::DoesRouteCross(DirectLine, Blocker));

	const FCustomNavPathResult Result = Env.GetSubsystem().FindPath(Request);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Around the block"), Result, Request);
	TestEqual(TEXT("Revision of the queried mesh"), Result.Revision, Mesh->Revision);
	TestTrue(TEXT("The route turns around the block"), Result.Waypoints.Num() >= MinTurningWaypoints);
	TestFalse(TEXT("The route does not cross the block"),
		FCustomNavPathTestChecks::DoesRouteCross(Result.Waypoints, Blocker));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Endpoint projection in a region far from the world origin
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPathProjectionTest, "CustomNavigation.Path.Projection", FCustomNavPathTestEnv::Flags)

bool FCustomNavPathProjectionTest::RunTest(const FString& Parameters)
{
	constexpr double PlaneHalfSize = 800.0;
	constexpr double EndpointOffset = 600.0;
	/** Higher above the floor than the default vertical projection extent reaches. */
	constexpr double LiftHeight = 1000.0;
	constexpr double LiftedExtentMargin = 200.0;
	FCustomNavPathTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FVector Center(500000.0, -350000.0, 2500.0);
	const FCustomNavRegionKey Key(TEXT("Translated"), TEXT("Default"));
	Env.GetProvider().AddPlane(Center, FVector2D(PlaneHalfSize));
	if (!Env.BuildRegion(Key, Center, FCustomNavBuildSettings()))
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Start = Center - FVector(EndpointOffset, 0.0, 0.0);
	const FVector Goal = Center + FVector(EndpointOffset, 0.0, 0.0);
	const FVector Lift(0.0, 0.0, LiftHeight);

	const FCustomNavPathRequest OnFloor = FCustomNavPathTestEnv::MakePathRequest(Key, Start, Goal);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Translated region"), Subsystem.FindPath(OnFloor), OnFloor);

	const FCustomNavPathRequest LiftedStart = FCustomNavPathTestEnv::MakePathRequest(Key, Start + Lift, Goal);
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Start above the extent"), Subsystem.FindPath(LiftedStart), ECustomNavPathStatus::StartOffMesh);
	const FCustomNavPathRequest LiftedGoal = FCustomNavPathTestEnv::MakePathRequest(Key, Start, Goal + Lift);
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Goal above the extent"), Subsystem.FindPath(LiftedGoal), ECustomNavPathStatus::GoalOffMesh);
	const FCustomNavPathRequest BothLifted = FCustomNavPathTestEnv::MakePathRequest(Key, Start + Lift, Goal + Lift);
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Both above the extent"), Subsystem.FindPath(BothLifted), ECustomNavPathStatus::StartOffMesh);

	// A taller extent reaches the floor: the route starts on the floor below the requested point, not in the air.
	FCustomNavPathRequest TallExtent = LiftedStart;
	TallExtent.ProjectionExtent.Z = LiftHeight + LiftedExtentMargin;
	const FCustomNavPathResult Projected = Subsystem.FindPath(TallExtent);
	TestEqual(TEXT("Taller extent: complete"), Projected.Status, ECustomNavPathStatus::Complete);
	if (TestTrue(TEXT("Taller extent: waypoints"), Projected.Waypoints.Num() >= 2))
	{
		const FVector& First = Projected.Waypoints[0];
		TestTrue(FString::Printf(TEXT("Taller extent: start below the request (got %s)"), *First.ToString()),
			FCustomNavPathTestChecks::IsNearXY(First, Start));
		TestTrue(TEXT("Taller extent: start on the floor"),
			FMath::Abs(First.Z - Center.Z) <= FCustomNavPathTestChecks::SurfaceToleranceZ);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Invalid requests are rejected before any mesh is searched
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPathInvalidInputTest, "CustomNavigation.Path.InvalidInput", FCustomNavPathTestEnv::Flags)

bool FCustomNavPathInvalidInputTest::RunTest(const FString& Parameters)
{
	constexpr double PlaneHalfSize = 800.0;
	constexpr double EndpointOffset = 600.0;
	constexpr int32 NumInvalidCases = 11;
	/** Just past the largest accepted extent. */
	constexpr double ExtentOverflow = 1.0;
	const double NaN = std::numeric_limits<double>::quiet_NaN();
	FCustomNavPathTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("Input"), TEXT("Default"));
	Env.GetProvider().AddPlane(Center, FVector2D(PlaneHalfSize));
	if (!Env.BuildRegion(Key, Center, FCustomNavBuildSettings()))
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FCustomNavPathRequest Valid = FCustomNavPathTestEnv::MakePathRequest(
		Key, Center - FVector(EndpointOffset, 0.0, 0.0), Center + FVector(EndpointOffset, 0.0, 0.0));
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Valid request"), Subsystem.FindPath(Valid), Valid);
	FCustomNavPathRequest LargestExtent = Valid;
	LargestExtent.ProjectionExtent = FVector(FCustomNavPathRequest::MaxProjectionExtent);
	FCustomNavPathTestChecks::TestCompleteRoute(
		*this, TEXT("Largest extent"), Subsystem.FindPath(LargestExtent), LargestExtent);

	TArray<TPair<FString, FCustomNavPathRequest>> Cases;
	Cases.Reserve(NumInvalidCases);
	FCustomNavPathRequest Request = Valid;
	Request.Key.RegionId = NAME_None;
	Cases.Emplace(TEXT("No region id"), Request);
	Request = Valid;
	Request.Start.X = NaN;
	Cases.Emplace(TEXT("NaN start"), Request);
	Request = Valid;
	Request.Goal.Z = NaN;
	Cases.Emplace(TEXT("NaN goal"), Request);
	Request = Valid;
	Request.ProjectionExtent = FVector::ZeroVector;
	Cases.Emplace(TEXT("Zero extent"), Request);
	Request = Valid;
	Request.ProjectionExtent.Y = -Request.ProjectionExtent.Y;
	Cases.Emplace(TEXT("Negative extent"), Request);
	Request = Valid;
	Request.ProjectionExtent.X = NaN;
	Cases.Emplace(TEXT("NaN extent"), Request);
	Request = Valid;
	Request.ProjectionExtent.Y = FCustomNavPathRequest::MaxProjectionExtent + ExtentOverflow;
	Cases.Emplace(TEXT("Extent too large"), Request);
	Request = Valid;
	Request.Limits.MaxSearchNodes = FCustomNavPathLimits::MinSearchNodes - 1;
	Cases.Emplace(TEXT("Too few search nodes"), Request);
	Request = Valid;
	Request.Limits.MaxSearchNodes = FCustomNavPathLimits::MaxSearchNodesLimit + 1;
	Cases.Emplace(TEXT("Too many search nodes"), Request);
	Request = Valid;
	Request.Limits.MaxCorridorPolygons = 0;
	Cases.Emplace(TEXT("No corridor buffer"), Request);
	Request = Valid;
	Request.Limits.MaxWaypoints = 0;
	Cases.Emplace(TEXT("No waypoint buffer"), Request);

	for (const TPair<FString, FCustomNavPathRequest>& Case : Cases)
	{
		TestFalse(FString::Printf(TEXT("%s: request reports itself invalid"), *Case.Key), Case.Value.IsValid());
		FCustomNavPathTestChecks::TestFailure(
			*this, Case.Key, Subsystem.FindPath(Case.Value), ECustomNavPathStatus::InvalidInput);
	}
	return true;
}

#endif
