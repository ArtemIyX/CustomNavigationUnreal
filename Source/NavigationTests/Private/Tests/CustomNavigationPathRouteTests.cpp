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
	const FCustomNavPathResult OnFloorResult = Subsystem.FindPath(OnFloor);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Translated region"), OnFloorResult, OnFloor);
	if (OnFloorResult.HasRoute() && OnFloorResult.Waypoints.Num() >= 2)
	{
		constexpr double HeightOffset = 2.0;
		constexpr double TightExtent = 1.0;
		FCustomNavPathRequest Quantized = OnFloor;
		Quantized.Start = OnFloorResult.Waypoints[0];
		Quantized.Goal = OnFloorResult.Waypoints.Last();
		Quantized.ProjectionExtent.Z = TightExtent;
		Quantized.Start.Z += HeightOffset;
		FCustomNavPathTestChecks::TestFailure(*this, TEXT("Start outside the exact box"), Subsystem.FindPath(Quantized),
			ECustomNavPathStatus::StartOffMesh);
		Quantized.Goal.Z += HeightOffset;
		FCustomNavPathTestChecks::TestFailure(*this, TEXT("Both outside the exact box"), Subsystem.FindPath(Quantized),
			ECustomNavPathStatus::StartOffMesh);
		Quantized.Start.Z -= HeightOffset;
		FCustomNavPathTestChecks::TestFailure(*this, TEXT("Goal outside the exact box"), Subsystem.FindPath(Quantized),
			ECustomNavPathStatus::GoalOffMesh);
		Quantized.ProjectionExtent.Z = HeightOffset;
		const FCustomNavPathResult OnBoundary = Subsystem.FindPath(Quantized);
		TestEqual(TEXT("Goal on the box face"), OnBoundary.Status, ECustomNavPathStatus::Complete);
		if (OnBoundary.HasRoute())
		{
			TestEqual(
				TEXT("Goal projected to the box face"), OnBoundary.Waypoints.Last(), OnFloorResult.Waypoints.Last());
		}
	}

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
	constexpr double UnrepresentableCoordinate = 1e40;
	constexpr double DistantCoordinate = 1e15;
	FCustomNavPathRequest Oversized = Valid;
	Oversized.Start.X = UnrepresentableCoordinate;
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Finite start outside float range"),
		Subsystem.FindPath(Oversized), ECustomNavPathStatus::InvalidInput);
	Oversized.Start.X = DistantCoordinate;
	Oversized.Goal.Y = UnrepresentableCoordinate;
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Finite goal outside float range"), Subsystem.FindPath(Oversized),
		ECustomNavPathStatus::InvalidInput);
	Oversized.Goal = Valid.Goal;
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Distant start"), Subsystem.FindPath(Oversized), ECustomNavPathStatus::StartOffMesh);
	Oversized.Start = Valid.Start;
	Oversized.Goal.Y = DistantCoordinate;
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Distant goal"), Subsystem.FindPath(Oversized), ECustomNavPathStatus::GoalOffMesh);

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPathCompactProjectionTest, "CustomNavigation.Path.CompactProjection", FCustomNavPathTestEnv::Flags)

bool FCustomNavPathCompactProjectionTest::RunTest(const FString& Parameters)
{
	constexpr double HalfTileSize = 50.0;
	constexpr double HalfTileHeight = 20.0;
	constexpr double HalfFloorSize = 40.0;
	constexpr double EndpointOffset = 20.0;
	FCustomNavPathTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	Env.GetProvider().AddPlane(FVector::ZeroVector, FVector2D(HalfFloorSize));
	FCustomNavRegionRequest Region;
	Region.Key = FCustomNavRegionKey(TEXT("CompactProjection"), TEXT("Default"));
	Region.WorldBounds = FBox::BuildAABB(FVector::ZeroVector, FVector(HalfTileSize, HalfTileSize, HalfTileHeight));
	Region.Settings.CellSize = 1.0f;
	Region.Settings.CellHeight = 1.0f;
	Region.Settings.AgentRadius = 2.0f;
	Region.Settings.AgentHeight = 12.0f;
	Region.Settings.AgentMaxClimb = 2.0f;
	Region.Settings.bBuildDetailMesh = false;
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const uint64 Revision = Subsystem.RequestRegionBuild(Region);
	Env.BuildUntilIdle();
	if (!TestTrue(TEXT("Compact region published"), Subsystem.GetPublishedRegion(Region.Key).IsValid()))
	{
		return false;
	}
	FCustomNavPathRequest Request = FCustomNavPathTestEnv::MakePathRequest(
		Region.Key, FVector(-EndpointOffset, 0.0, 0.0), FVector(EndpointOffset, 0.0, 0.0));
	Request.ProjectionExtent = FVector(FCustomNavPathRequest::MaxProjectionExtent);
	const FCustomNavPathResult Result = Subsystem.FindPath(Request);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Compact region with maximum extent"), Result, Request);
	TestEqual(TEXT("Compact region revision"), Result.Revision, Revision);
	return true;
}

#endif
