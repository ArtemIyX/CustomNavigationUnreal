// Created by Stalker7274

#include "Tests/CustomNavigationRaycastTestChecks.h"
#include "Tests/CustomNavigationReachabilityTestChecks.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Tests/CustomNavigationSpatialTestClient.h"
#include "Tests/CustomNavigationSpatialTestScene.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A start polygon with its location past an edge along no axis starts the trace on that edge, outward and inward
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRaycastStartPolygonTest, "CustomNavigation.Runtime.Raycast.StartPolygon", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRaycastStartPolygonTest::RunTest(const FString& Parameters)
{
	using FScene = FCustomNavSpatialTestScene;
	// Many points along the diagonal, so some edge points round to just outside their polygon.
	constexpr int32 NumSamples = 64;
	constexpr double HalfSample = 0.5;
	// The middle of the diagonal, where the triangle is the nearest surface; near its ends the next tiles' floors are.
	constexpr double MinFraction = 0.25;
	constexpr double MaxFraction = 0.75;
	// Far enough past the diagonal to be off the navmesh, which the agent radius keeps inside it [cm].
	constexpr double Offset = 100.0;
	constexpr double SearchReach = 250.0;
	constexpr double FarAway = 100000.0;
	const FVector Center(0.0, 0.0, 0.0);
	const FVector Outward = FVector(1.0, 1.0, 0.0).GetSafeNormal();
	const FCustomNavRegionKey Key(TEXT("RaycastStartPolygon"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.BuildRegion(FScene::MakeWedgeRegion(Key, Center)).IsValid())
	{
		return false;
	}
	const FCustomNavSpatialTestClient Client(*this, Env.GetRuntime());
	const FCustomNavRaycastTestChecks Raycasts(*this);
	for (int32 Index = 0; Index < NumSamples; ++Index)
	{
		const double Fraction = MinFraction + (MaxFraction - MinFraction) * (Index + HalfSample) / NumSamples;
		const FVector Away = FScene::GetWedgeEdgePoint(Center, Fraction) + Outward * Offset;
		FCustomNavProjectionRequest Nearest = FScene::MakeProjection(Key, Away);
		Nearest.Extent = FVector(SearchReach);
		const FString What = FString::Printf(TEXT("Past the diagonal at %.3f"), Fraction);
		const FCustomNavPolygonRef Polygon = Client.Project(What, Nearest).Polygon;
		const FString Out = What + TEXT(", outward");
		const FCustomNavRaycastResult OutResult = Client.Raycast(
			Out, FScene::WithStartPolygon(FScene::MakeRaycast(Key, Away, Away + Outward * FarAway), Polygon));
		Raycasts.TestFromPolygon(Out, OutResult, Polygon);
		TestTrue(FString::Printf(TEXT("%s: blocked at the diagonal"), *Out), OutResult.bIsBlocked != 0);
		const FString In = What + TEXT(", inward");
		const FCustomNavRaycastResult InResult = Client.Raycast(
			In, FScene::WithStartPolygon(FScene::MakeRaycast(Key, Away, FScene::GetWedgeCenter(Center)), Polygon));
		Raycasts.TestFromPolygon(In, InResult, Polygon);
		TestFalse(FString::Printf(TEXT("%s: clear across the triangle"), *In), InResult.bIsBlocked != 0);
	}
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A search from a start polygon matches the search from its location, also when the location is off the polygon
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavReachabilityStartPolygonTest,
	"CustomNavigation.Runtime.Reachability.StartPolygon", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavReachabilityStartPolygonTest::RunTest(const FString& Parameters)
{
	using FScene = FCustomNavSpatialTestScene;
	constexpr float Budget = 10000.f;
	constexpr double FarAway = 100000.0;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("ReachabilityStartPolygon"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FCustomNavRegionMeshPtr Mesh = Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center));
	if (!Mesh.IsValid())
	{
		return false;
	}
	const FCustomNavSpatialTestClient Client(*this, Env.GetRuntime());
	const FCustomNavReachabilityTestChecks Checks(*this);
	const FCustomNavReachabilityRequest ByLocation =
		FScene::MakeReachability(Key, FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0)), Budget);
	const FCustomNavReachabilityResult Located = Client.FindReachable(TEXT("From the location"), ByLocation);
	Checks.TestComplete(TEXT("From the location"), Located, Mesh->Revision);

	const FCustomNavReachabilityRequest ByPolygon = FScene::WithStartPolygon(ByLocation, Located.StartPolygon);
	const FCustomNavReachabilityResult OnPolygon = Client.FindReachable(TEXT("From the polygon"), ByPolygon);
	Checks.TestComplete(TEXT("From the polygon"), OnPolygon, Mesh->Revision);
	TestTrue(TEXT("From the polygon: starts on it"), OnPolygon.StartPolygon == Located.StartPolygon);
	TestEqual(TEXT("From the polygon: the same polygons"), OnPolygon.Polygons.Num(), Located.Polygons.Num());

	FCustomNavReachabilityRequest OffPolygon = ByPolygon;
	OffPolygon.Start.Location.X += FarAway;
	const FCustomNavReachabilityResult FromEdge = Client.FindReachable(TEXT("From the polygon's edge"), OffPolygon);
	Checks.TestComplete(TEXT("From the polygon's edge"), FromEdge, Mesh->Revision);
	TestTrue(TEXT("From the polygon's edge: starts on it"), FromEdge.StartPolygon == Located.StartPolygon);

	FCustomNavPolygonRef Stale = Located.StartPolygon;
	++Stale.Revision;
	const FCustomNavReachabilityResult Refused =
		Client.FindReachable(TEXT("Other revision"), FScene::WithStartPolygon(ByLocation, Stale));
	TestEqual(TEXT("Other revision: status"), Refused.Status, ECustomNavQueryStatus::InvalidStart);
	TestTrue(TEXT("Other revision: revision"), Refused.Revision == Mesh->Revision);
	TestTrue(TEXT("Other revision: nothing found"), Refused.Polygons.IsEmpty());
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

#endif
