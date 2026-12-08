#include "Navigation/CustomNavigationPathQuery.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Navigation/CustomNavigationDetourTileDataDeleter.h"
#include "Navigation/CustomNavigationPathRequest.h"
#include "Navigation/CustomNavigationPathResult.h"
#include "Navigation/Internal/CustomNavigationDetourMesh.h"
#include "Misc/AutomationTest.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
#include "Detour/DetourNavMeshBuilder.h"
#include "Detour/DetourNavMeshQuery.h"
THIRD_PARTY_INCLUDES_END

using namespace CustomNavRecast;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavReachedGoalNodeLimitTest, "CustomNavigation.Path.ReachedGoalNodeLimit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCustomNavReachedGoalNodeLimitTest::RunTest(const FString& Parameters)
{
	const uint16 Vertices[] = {
		2, 0, 2, 2, 0, 4, 4, 0, 4, 4, 0, 2, 0, 0, 2, 0, 0, 4, 2, 0, 6, 4, 0, 6, 6, 0, 4, 6, 0, 2, 2, 0, 0, 4, 0, 0};
	constexpr uint16 NoNeighbor = 0xffff;
	// The start polygon has four neighbors. Its first edge leads to the goal.
	const uint16 Polygons[] = {0, 1, 2, 3, 1, 2, 3, 4, 4, 5, 1, 0, NoNeighbor, NoNeighbor, 0, NoNeighbor, 1, 6, 7, 2,
		NoNeighbor, NoNeighbor, NoNeighbor, 0, 3, 2, 8, 9, 0, NoNeighbor, NoNeighbor, NoNeighbor, 10, 0, 3, 11,
		NoNeighbor, 0, NoNeighbor, NoNeighbor};
	constexpr uint16 Walkable = FCustomNavDetourMesh::WalkablePolyFlag;
	const uint16 Flags[] = {Walkable, Walkable, Walkable, Walkable, Walkable};
	const uint8 Areas[UE_ARRAY_COUNT(Flags)] = {};
	dtNavMeshCreateParams Params{};
	Params.verts = Vertices;
	Params.vertCount = UE_ARRAY_COUNT(Vertices) / 3;
	Params.polys = Polygons;
	Params.polyFlags = Flags;
	Params.polyAreas = Areas;
	Params.polyCount = UE_ARRAY_COUNT(Flags);
	Params.nvp = 4;
	Params.bmax[0] = 6.0f;
	Params.bmax[1] = 2.0f;
	Params.bmax[2] = 6.0f;
	Params.cs = 1.0f;
	Params.ch = 1.0f;
	Params.walkableHeight = 2.0f;
	Params.buildBvTree = true;

	uint8* Data = nullptr;
	int32 DataSize = 0;
	if (!TestTrue(TEXT("Create branching tile"), dtCreateNavMeshData(&Params, &Data, &DataSize)))
	{
		return false;
	}
	TUniquePtr<uint8, FCustomNavDetourTileDataDeleter> TileData(Data);
	FCustomNavDetourMesh::FNavMeshPtr NavMesh(dtAllocNavMesh());
	if (!TestTrue(TEXT("Initialize branching tile"),
			NavMesh.IsValid() && dtStatusSucceed(NavMesh->init(TileData.Get(), DataSize, DT_TILE_FREE_DATA))))
	{
		return false;
	}
	static_cast<void>(TileData.Release());
	const FCustomNavDetourMesh Mesh(MoveTemp(NavMesh), FVector::ZeroVector, DataSize);
	const dtNavMesh& Detour = Mesh.GetNavMesh();
	dtNavMeshQuery RawQuery;
	constexpr int32 NodeLimit = FCustomNavPathLimits::MinSearchNodes;
	if (!TestTrue(TEXT("Initialize raw query"), dtStatusSucceed(RawQuery.init(&Detour, NodeLimit))))
	{
		return false;
	}

	const dtPolyRef StartRef = Detour.getPolyRefBase(Detour.getTile(0));
	const dtPolyRef GoalRef = StartRef | 1;
	const float Start[] = {3.0f, 0.0f, 3.0f};
	const float Goal[] = {1.0f, 0.0f, 3.0f};
	const dtQueryFilter Filter;
	dtPolyRef Corridor[UE_ARRAY_COUNT(Flags)] = {};
	int32 CorridorSize = 0;
	const dtStatus RawStatus =
		RawQuery.findPath(StartRef, GoalRef, Start, Goal, &Filter, Corridor, &CorridorSize, UE_ARRAY_COUNT(Corridor));
	TestTrue(TEXT("Detour exhausted the pool"), dtStatusDetail(RawStatus, DT_OUT_OF_NODES));
	TestFalse(TEXT("Detour reports a complete corridor"), dtStatusDetail(RawStatus, DT_PARTIAL_RESULT));
	if (TestTrue(TEXT("Detour returned a corridor"), dtStatusSucceed(RawStatus) && CorridorSize > 0))
	{
		TestEqual(TEXT("Detour reached the goal"), Corridor[CorridorSize - 1], GoalRef);
	}

	FCustomNavPathRequest Request;
	Request.Key = FCustomNavRegionKey(TEXT("ReachedGoalNodeLimit"), TEXT("Default"));
	Request.Start = FVector(Start[0], Start[2], Start[1]);
	Request.Goal = FVector(Goal[0], Goal[2], Goal[1]);
	Request.ProjectionExtent = FVector(0.25);
	Request.Limits.MaxSearchNodes = NodeLimit;
	FCustomNavPathQuery Query;
	const FCustomNavPathResult Limited = Query.FindPath(Mesh, Request);
	TestEqual(TEXT("Exhausted query fails"), Limited.Status, ECustomNavPathStatus::QueryLimitExceeded);
	TestTrue(TEXT("Exhausted query has no waypoints"), Limited.Waypoints.IsEmpty());

	Request.Limits.MaxSearchNodes = Params.polyCount;
	const FCustomNavPathResult Complete = Query.FindPath(Mesh, Request);
	TestEqual(TEXT("Query with enough nodes completes"), Complete.Status, ECustomNavPathStatus::Complete);
	TestFalse(TEXT("Complete query has waypoints"), Complete.Waypoints.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavClosestPartialEndpointTest, "CustomNavigation.Path.ClosestPartialEndpoint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCustomNavClosestPartialEndpointTest::RunTest(const FString& Parameters)
{
	const uint16 Vertices[] = {0, 0, 0, 0, 0, 100, 100, 0, 100, 100, 0, 0, 300, 0, 100, 300, 0, 0, 310, 0, 80, 310, 0,
		100, 330, 0, 100, 330, 0, 80};
	constexpr uint16 NoNeighbor = 0xffff;
	const uint16 Polygons[] = {0, 1, 2, 3, NoNeighbor, NoNeighbor, 1, NoNeighbor, 3, 2, 4, 5, 0, NoNeighbor, NoNeighbor,
		NoNeighbor, 6, 7, 8, 9, NoNeighbor, NoNeighbor, NoNeighbor, NoNeighbor};
	constexpr uint16 Walkable = FCustomNavDetourMesh::WalkablePolyFlag;
	const uint16 Flags[] = {Walkable, Walkable, Walkable};
	const uint8 Areas[UE_ARRAY_COUNT(Flags)] = {};
	dtNavMeshCreateParams Params{};
	Params.verts = Vertices;
	Params.vertCount = UE_ARRAY_COUNT(Vertices) / 3;
	Params.polys = Polygons;
	Params.polyFlags = Flags;
	Params.polyAreas = Areas;
	Params.polyCount = UE_ARRAY_COUNT(Flags);
	Params.nvp = 4;
	Params.bmax[0] = 330.0f;
	Params.bmax[1] = 4.0f;
	Params.bmax[2] = 100.0f;
	Params.cs = 1.0f;
	Params.ch = 1.0f;
	Params.buildBvTree = true;

	uint8* Data = nullptr;
	int32 DataSize = 0;
	if (!TestTrue(TEXT("Create tile with a disconnected goal"), dtCreateNavMeshData(&Params, &Data, &DataSize)))
	{
		return false;
	}
	TUniquePtr<uint8, FCustomNavDetourTileDataDeleter> TileData(Data);
	FCustomNavDetourMesh::FNavMeshPtr NavMesh(dtAllocNavMesh());
	if (!TestTrue(TEXT("Initialize tile with a disconnected goal"),
			NavMesh.IsValid() && dtStatusSucceed(NavMesh->init(TileData.Get(), DataSize, DT_TILE_FREE_DATA))))
	{
		return false;
	}
	static_cast<void>(TileData.Release());
	const FCustomNavDetourMesh Mesh(MoveTemp(NavMesh), FVector::ZeroVector, DataSize);

	// The first portal midpoint (100, 50) is farther from the goal than the start.
	FCustomNavPathRequest Request;
	Request.Key = FCustomNavRegionKey(TEXT("ClosestPartialEndpoint"), TEXT("Default"));
	Request.Start = FVector(99.0, 90.0, 0.0);
	Request.Goal = FVector(320.0, 90.0, 0.0);
	Request.ProjectionExtent = FVector(1.0);
	FCustomNavPathQuery Query;
	const FCustomNavPathResult Partial = Query.FindPath(Mesh, Request);
	TestEqual(TEXT("Disconnected goal produces a partial route"), Partial.Status, ECustomNavPathStatus::Partial);
	if (TestTrue(TEXT("Partial route has a destination"), !Partial.Waypoints.IsEmpty()))
	{
		TestEqual(TEXT("Partial route enters the closer reachable polygon"), Partial.Waypoints.Last(),
			FVector(300.0, 90.0, 0.0));
	}

	Request.Limits.MaxCorridorPolygons = 1;
	const FCustomNavPathResult Limited = Query.FindPath(Mesh, Request);
	TestEqual(TEXT("Closest partial corridor still honors its limit"), Limited.Status,
		ECustomNavPathStatus::QueryLimitExceeded);
	TestTrue(TEXT("Limited route has no waypoints"), Limited.Waypoints.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavSubFloatProjectionTest, "CustomNavigation.Path.SubFloatProjection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCustomNavSubFloatProjectionTest::RunTest(const FString& Parameters)
{
	// Two flat islands leave enough room for both the tiny-box endpoints and their routing anchors.
	const uint16 Vertices[] = {
		32760, 0, 0, 32760, 0, 20, 32800, 0, 20, 32800, 0, 0, 32760, 0, 25, 32760, 0, 35, 32800, 0, 35, 32800, 0, 25};
	constexpr uint16 NoNeighbor = 0xffff;
	const uint16 Polygons[] = {0, 1, 2, 3, NoNeighbor, NoNeighbor, NoNeighbor, NoNeighbor, 4, 5, 6, 7, NoNeighbor,
		NoNeighbor, NoNeighbor, NoNeighbor};
	constexpr uint16 Walkable = FCustomNavDetourMesh::WalkablePolyFlag;
	const uint16 Flags[] = {Walkable, Walkable};
	const uint8 Areas[UE_ARRAY_COUNT(Flags)] = {};
	dtNavMeshCreateParams Params{};
	Params.verts = Vertices;
	Params.vertCount = UE_ARRAY_COUNT(Vertices) / 3;
	Params.polys = Polygons;
	Params.polyFlags = Flags;
	Params.polyAreas = Areas;
	Params.polyCount = UE_ARRAY_COUNT(Flags);
	Params.nvp = 4;
	Params.bmax[0] = 32800.0f;
	Params.bmax[1] = 4.0f;
	Params.bmax[2] = 35.0f;
	Params.cs = 1.0f;
	Params.ch = 1.0f;
	Params.buildBvTree = true;

	uint8* Data = nullptr;
	int32 DataSize = 0;
	if (!TestTrue(TEXT("Create tile for sub-float projection"), dtCreateNavMeshData(&Params, &Data, &DataSize)))
	{
		return false;
	}
	TUniquePtr<uint8, FCustomNavDetourTileDataDeleter> TileData(Data);
	FCustomNavDetourMesh::FNavMeshPtr NavMesh(dtAllocNavMesh());
	if (!TestTrue(TEXT("Initialize tile for sub-float projection"),
			NavMesh.IsValid() && dtStatusSucceed(NavMesh->init(TileData.Get(), DataSize, DT_TILE_FREE_DATA))))
	{
		return false;
	}
	static_cast<void>(TileData.Release());
	const FCustomNavDetourMesh Mesh(MoveTemp(NavMesh), FVector::ZeroVector, DataSize);

	constexpr double SubFloatX = 32768.001953125;
	constexpr double SameFloatX = 32768.0015;
	constexpr double TinyHalfExtent = 0.001;
	FCustomNavPathRequest Request;
	Request.Key = FCustomNavRegionKey(TEXT("SubFloatProjection"), TEXT("Default"));
	Request.Start = FVector(SubFloatX, 10.0, 0.0);
	Request.Goal = FVector(SubFloatX + 10.0, 10.0, 0.0);
	Request.ProjectionExtent = FVector(TinyHalfExtent);
	FCustomNavPathQuery Query;
	const FCustomNavPathResult Complete = Query.FindPath(Mesh, Request);
	TestEqual(TEXT("Sub-float start and goal project"), Complete.Status, ECustomNavPathStatus::Complete);
	if (TestTrue(TEXT("Complete route contains both endpoints"), Complete.Waypoints.Num() >= 2))
	{
		TestTrue(TEXT("First waypoint retains the exact projected start"), Complete.Waypoints[0] == Request.Start);
		TestTrue(TEXT("Last waypoint retains the exact projected goal"), Complete.Waypoints.Last() == Request.Goal);
	}

	Request.Goal.X = SameFloatX;
	TestEqual(TEXT("Distinct exact endpoints round to the same float"), static_cast<float>(SubFloatX),
		static_cast<float>(SameFloatX));
	Request.Limits.MaxWaypoints = 1;
	const FCustomNavPathResult Limited = Query.FindPath(Mesh, Request);
	TestEqual(TEXT("Limit counts the two exact endpoints"), Limited.Status, ECustomNavPathStatus::QueryLimitExceeded);
	TestTrue(TEXT("Limited route publishes no waypoints"), Limited.Waypoints.IsEmpty());
	Request.Limits.MaxWaypoints = 2;
	const FCustomNavPathResult Collapsed = Query.FindPath(Mesh, Request);
	TestEqual(TEXT("Two waypoints fit the collapsed route"), Collapsed.Status, ECustomNavPathStatus::Complete);
	if (TestEqual(TEXT("Collapsed route includes distinct endpoints"), Collapsed.Waypoints.Num(), 2))
	{
		TestTrue(TEXT("Collapsed start retains precision"), Collapsed.Waypoints[0] == Request.Start);
		TestTrue(TEXT("Collapsed goal retains precision"), Collapsed.Waypoints[1] == Request.Goal);
	}

	Request.Goal.Y = 30.0;
	Request.Limits = FCustomNavPathLimits();
	const FCustomNavPathResult Partial = Query.FindPath(Mesh, Request);
	TestEqual(
		TEXT("Sub-float goal on another island yields a partial route"), Partial.Status, ECustomNavPathStatus::Partial);
	if (TestTrue(TEXT("Partial route includes the reachable endpoint"), Partial.Waypoints.Num() >= 2))
	{
		TestTrue(TEXT("Partial start retains precision"), Partial.Waypoints[0] == Request.Start);
		TestEqual(TEXT("Partial route stays on the start island"), Partial.Waypoints.Last().Y, 20.0);
	}
	return true;
}

#endif
