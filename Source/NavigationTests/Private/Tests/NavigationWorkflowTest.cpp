#include "Misc/AutomationTest.h"
#include "Recast.h"
#include "DetourAlloc.h"
#include "DetourNavMesh.h"
#include "DetourNavMeshBuilder.h"
#include "DetourNavMeshQuery.h"

using namespace CustomNavRecast;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRecastHeightfieldWorkflowTest,
	"CustomNavigation.Workflow.Recast.Heightfield",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FRecastHeightfieldWorkflowTest::RunTest(const FString& Parameters)
{
	rcContext Context(false);
	const float MinBounds[3] = {0.0f, 0.0f, 0.0f};
	const float MaxBounds[3] = {2.0f, 4.0f, 2.0f};
	int Width = 0;
	int Height = 0;
	rcCalcGridSize(MinBounds, MaxBounds, 1.0f, &Width, &Height);
	TestEqual(TEXT("Grid width"), Width, 2);
	TestEqual(TEXT("Grid height"), Height, 2);

	rcHeightfield Field;
	if (!TestTrue(TEXT("Create heightfield"), rcCreateHeightfield(&Context, Field, Width, Height, MinBounds, MaxBounds, 1.0f, 1.0f)))
	{
		return false;
	}

	if (!TestTrue(TEXT("Add first walkable span"), rcAddSpan(&Context, Field, 0, 0, 0, 1, RC_WALKABLE_AREA, 0)) ||
		!TestTrue(TEXT("Add second walkable span"), rcAddSpan(&Context, Field, 1, 0, 0, 1, RC_WALKABLE_AREA, 0)) ||
		!TestTrue(TEXT("Add unwalkable span"), rcAddSpan(&Context, Field, 0, 1, 0, 1, RC_NULL_AREA, 0)))
	{
		return false;
	}

	rcCompactHeightfield Compact;
	if (!TestTrue(TEXT("Build compact heightfield"), rcBuildCompactHeightfield(&Context, 2, 1, Field, Compact)))
	{
		return false;
	}
	TestEqual(TEXT("Only walkable spans are retained"), Compact.spanCount, 2);
	TestEqual(TEXT("First cell has one span"), static_cast<int32>(Compact.cells[0].count), 1);
	TestEqual(TEXT("Second cell has one span"), static_cast<int32>(Compact.cells[1].count), 1);
	TestEqual(TEXT("Unwalkable cell has no spans"), static_cast<int32>(Compact.cells[2].count), 0);
	TestEqual(TEXT("Empty cell has no spans"), static_cast<int32>(Compact.cells[3].count), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDetourNavigationWorkflowTest,
	"CustomNavigation.Workflow.Detour.Navigation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDetourNavigationWorkflowTest::RunTest(const FString& Parameters)
{
	const unsigned short Vertices[] = {0, 0, 0, 0, 0, 4, 4, 0, 4, 4, 0, 0};
	const unsigned short Polygons[] = {0, 1, 2, 3, 0xffff, 0xffff, 0xffff, 0xffff};
	const unsigned short Flags[] = {1};
	const unsigned char Areas[] = {0};
	dtNavMeshCreateParams Params{};
	Params.verts = Vertices;
	Params.vertCount = 4;
	Params.polys = Polygons;
	Params.polyFlags = Flags;
	Params.polyAreas = Areas;
	Params.polyCount = 1;
	Params.nvp = 4;
	Params.bmax[0] = 4.0f;
	Params.bmax[1] = 2.0f;
	Params.bmax[2] = 4.0f;
	Params.cs = 1.0f;
	Params.ch = 1.0f;
	Params.walkableHeight = 2.0f;
	Params.walkableRadius = 0.0f;
	Params.walkableClimb = 1.0f;
	Params.buildBvTree = true;

	unsigned char* Data = nullptr;
	int DataSize = 0;
	if (!TestTrue(TEXT("Create navmesh tile data"), dtCreateNavMeshData(&Params, &Data, &DataSize)))
	{
		return false;
	}

	dtNavMesh Mesh;
	const dtStatus MeshStatus = Mesh.init(Data, DataSize, DT_TILE_FREE_DATA);
	if (!TestTrue(TEXT("Initialize navmesh"), dtStatusSucceed(MeshStatus)))
	{
		dtFree(Data);
		return false;
	}
	dtNavMeshQuery Query;
	if (!TestTrue(TEXT("Initialize query"), dtStatusSucceed(Query.init(&Mesh, 64))))
	{
		return false;
	}

	const float Start[3] = {1.0f, 0.0f, 1.0f};
	const float End[3] = {3.0f, 0.0f, 3.0f};
	const float Extents[3] = {0.5f, 1.0f, 0.5f};
	const float Outside[3] = {10.0f, 0.0f, 10.0f};
	dtQueryFilter Filter;
	dtPolyRef StartRef = 0;
	dtPolyRef EndRef = 0;
	dtPolyRef OutsideRef = 0;
	TestTrue(TEXT("Find start polygon"), dtStatusSucceed(Query.findNearestPoly(Start, Extents, &Filter, &StartRef, nullptr)));
	TestTrue(TEXT("Find end polygon"), dtStatusSucceed(Query.findNearestPoly(End, Extents, &Filter, &EndRef, nullptr)));
	TestTrue(TEXT("Search outside mesh succeeds"), dtStatusSucceed(Query.findNearestPoly(Outside, Extents, &Filter, &OutsideRef, nullptr)));
	TestTrue(TEXT("Start polygon exists"), StartRef != 0);
	TestTrue(TEXT("End polygon exists"), EndRef != 0);
	TestTrue(TEXT("Outside search finds no polygon"), OutsideRef == 0);
	if (StartRef == 0 || EndRef == 0)
	{
		return false;
	}

	dtPolyRef Path[4] = {};
	int PathCount = 0;
	TestTrue(TEXT("Find path"), dtStatusSucceed(Query.findPath(StartRef, EndRef, Start, End, &Filter, Path, &PathCount, 4)));
	TestEqual(TEXT("Path contains one polygon"), PathCount, 1);
	if (PathCount > 0)
	{
		TestTrue(TEXT("Path contains the start polygon"), Path[0] == StartRef);
	}

	Filter.setExcludeFlags(1);
	dtPolyRef FilteredRef = 0;
	TestTrue(TEXT("Filtered search succeeds"), dtStatusSucceed(Query.findNearestPoly(Start, Extents, &Filter, &FilteredRef, nullptr)));
	TestTrue(TEXT("Excluded polygon is not returned"), FilteredRef == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDetourStrictProjectionTest, "CustomNavigation.Workflow.Detour.StrictProjection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDetourStrictProjectionTest::RunTest(const FString& Parameters)
{
	const uint16 Vertices[] = {0, 0, 0, 0, 0, 4, 4, 0, 4, 4, 0, 0, 4, 1, 0, 4, 1, 4, 8, 1, 4, 8, 1, 0};
	constexpr uint16 NoNeighbor = 0xffff;
	const uint16 Polygons[] = {0, 1, 2, 3, NoNeighbor, NoNeighbor, NoNeighbor, NoNeighbor, 4, 5, 6, 7, NoNeighbor,
		NoNeighbor, NoNeighbor, NoNeighbor};
	const uint16 Flags[] = {1, 1};
	const uint8 Areas[UE_ARRAY_COUNT(Flags)] = {};
	dtNavMeshCreateParams Params{};
	Params.verts = Vertices;
	Params.vertCount = UE_ARRAY_COUNT(Vertices) / 3;
	Params.polys = Polygons;
	Params.polyFlags = Flags;
	Params.polyAreas = Areas;
	Params.polyCount = UE_ARRAY_COUNT(Flags);
	Params.nvp = 4;
	constexpr uint16 MaxTileCells = TNumericLimits<uint16>::Max();
	Params.bmax[0] = MaxTileCells;
	Params.bmax[1] = 4.0f;
	Params.bmax[2] = 4.0f;
	Params.cs = 1.0f;
	Params.ch = 1.0f;
	Params.walkableClimb = 1.0f;
	Params.buildBvTree = true;

	uint8* Data = nullptr;
	int32 DataSize = 0;
	if (!TestTrue(TEXT("Create projection tile"), dtCreateNavMeshData(&Params, &Data, &DataSize)))
	{
		return false;
	}
	dtNavMesh Mesh;
	if (!TestTrue(TEXT("Initialize projection mesh"), dtStatusSucceed(Mesh.init(Data, DataSize, DT_TILE_FREE_DATA))))
	{
		dtFree(Data);
		return false;
	}
	dtNavMeshQuery Query;
	constexpr int32 NodeLimit = 8;
	if (!TestTrue(TEXT("Initialize projection query"), dtStatusSucceed(Query.init(&Mesh, NodeLimit))))
	{
		return false;
	}

	const dtNavMesh& ReadOnlyMesh = Mesh;
	const dtMeshTile* Tile = ReadOnlyMesh.getTile(0);
	const dtPolyRef LowPoly = Mesh.getPolyRefBase(Tile);
	const dtPolyRef HighPoly = LowPoly | 1;
	const float Center[] = {3.5f, 1.0f, 2.0f};
	const float Extents[] = {1.0f, 0.25f, 0.5f};
	const dtQueryFilter Filter;
	dtPolyRef Ref = 0;
	TestTrue(TEXT("Legacy projection succeeds"),
		dtStatusSucceed(Query.findNearestPoly(Center, Extents, &Filter, &Ref, nullptr)));
	TestEqual(TEXT("Legacy scoring prefers the polygon outside the box"), Ref, LowPoly);

	const double ExactCenter[] = {Center[0], Center[1], Center[2]};
	const double ExactExtents[] = {Extents[0], Extents[1], Extents[2]};
	float Point[3] = {};
	TestTrue(TEXT("Strict projection succeeds"),
		dtStatusSucceed(Query.findNearestPolyInTile(Tile, ExactCenter, ExactExtents, &Filter, &Ref, Point)));
	TestEqual(TEXT("Strict projection chooses the eligible polygon"), Ref, HighPoly);
	TestEqual(TEXT("Strict projection hits the eligible polygon height"), Point[1], 1.0f);

	const double WideCenter[] = {5.0, ExactCenter[1], ExactCenter[2]};
	const double WideExtents[] = {MaxTileCells, ExactExtents[1], ExactExtents[2]};
	TestTrue(TEXT("Projection spans a maximum-width tile"),
		dtStatusSucceed(Query.findNearestPolyInTile(Tile, WideCenter, WideExtents, &Filter, &Ref, Point)));
	TestEqual(TEXT("Maximum tile width retains the containing polygon"), Ref, HighPoly);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDetourClippedProjectionTest, "CustomNavigation.Workflow.Detour.ClippedProjection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDetourClippedProjectionTest::RunTest(const FString& Parameters)
{
	const uint16 Vertices[] = {0, 0, 20, 20, 0, 20, 20, 0, 0};
	constexpr uint16 NoNeighbor = 0xffff;
	const uint16 Polygons[] = {0, 1, 2, NoNeighbor, NoNeighbor, NoNeighbor};
	const uint16 Flags[] = {1};
	const uint8 Areas[] = {0};
	dtNavMeshCreateParams Params{};
	Params.verts = Vertices;
	Params.vertCount = 3;
	Params.polys = Polygons;
	Params.polyFlags = Flags;
	Params.polyAreas = Areas;
	Params.polyCount = 1;
	Params.nvp = 3;
	Params.bmax[0] = 20.0f;
	Params.bmax[1] = 2.0f;
	Params.bmax[2] = 20.0f;
	Params.cs = 1.0f;
	Params.ch = 1.0f;
	Params.buildBvTree = true;

	uint8* Data = nullptr;
	int32 DataSize = 0;
	if (!TestTrue(TEXT("Create diagonal projection tile"), dtCreateNavMeshData(&Params, &Data, &DataSize)))
	{
		return false;
	}
	dtNavMesh Mesh;
	if (!TestTrue(
			TEXT("Initialize diagonal projection tile"), dtStatusSucceed(Mesh.init(Data, DataSize, DT_TILE_FREE_DATA))))
	{
		dtFree(Data);
		return false;
	}
	const dtNavMesh& ReadOnlyMesh = Mesh;
	const dtMeshTile* Tile = ReadOnlyMesh.getTile(0);
	dtNavMeshQuery Query;
	constexpr int32 NodeLimit = 8;
	if (!TestTrue(TEXT("Initialize diagonal projection query"), dtStatusSucceed(Query.init(&Mesh, NodeLimit))))
	{
		return false;
	}

	const double Center[] = {8.0, 0.0, 8.0};
	const double Overlapping[] = {1.0, 1.0, 4.0};
	const double Touching[] = {1.0, 1.0, 3.0};
	const double Disjoint[] = {1.0, 1.0, 2.0};
	const dtQueryFilter Filter;
	dtPolyRef Ref = 0;
	float Point[3] = {};
	TestTrue(TEXT("Diagonal overlap query succeeds"),
		dtStatusSucceed(Query.findNearestPolyInTile(Tile, Center, Overlapping, &Filter, &Ref, Point)));
	TestEqual(TEXT("Diagonal overlap finds a polygon"), Ref, ReadOnlyMesh.getPolyRefBase(Tile));
	TestEqual(TEXT("Diagonal overlap projects to the closest in-box point"), FVector(Point[0], Point[1], Point[2]),
		FVector(9.0, 0.0, 11.0));

	TestTrue(TEXT("Corner-touch query succeeds"),
		dtStatusSucceed(Query.findNearestPolyInTile(Tile, Center, Touching, &Filter, &Ref, Point)));
	TestEqual(TEXT("Corner-touch finds a polygon"), Ref, ReadOnlyMesh.getPolyRefBase(Tile));
	TestTrue(TEXT("Disjoint box query succeeds"),
		dtStatusSucceed(Query.findNearestPolyInTile(Tile, Center, Disjoint, &Filter, &Ref, Point)));
	TestEqual(TEXT("Disjoint box has no projection"), Ref, dtPolyRef(0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDetourLargeClippedProjectionTest,
	"CustomNavigation.Workflow.Detour.LargeClippedProjection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDetourLargeClippedProjectionTest::RunTest(const FString& Parameters)
{
	constexpr uint16 GridWidth = 1000;
	const uint16 GridDepths[] = {1000, 101};
	const float CellSizes[] = {10000.0f, 1000.0f};
	const double Centers[][3] = {{-4999999.5, 0.0, 4999997.25}, {-9995.5, 0.0, 1009.2955}};
	const double Extents[][3] = {{1.0, 1.0, 2.25}, {1.0, 1.0, 0.25}};
	constexpr uint16 NoNeighbor = 0xffff;
	const uint16 Polygons[] = {0, 1, 2, NoNeighbor, NoNeighbor, NoNeighbor};
	const uint16 Flags[] = {1};
	const uint8 Areas[] = {0};
	for (int32 Case = 0; Case < UE_ARRAY_COUNT(GridDepths); ++Case)
	{
		const uint16 GridDepth = GridDepths[Case];
		const float CellSize = CellSizes[Case];
		const uint16 Vertices[] = {0, 0, GridDepth, GridWidth, 0, GridDepth, GridWidth, 0, 0};
		const float HalfWidth = GridWidth * CellSize / 2.0f;
		const float HalfDepth = GridDepth * CellSize / 2.0f;
		dtNavMeshCreateParams Params{};
		Params.verts = Vertices;
		Params.vertCount = 3;
		Params.polys = Polygons;
		Params.polyFlags = Flags;
		Params.polyAreas = Areas;
		Params.polyCount = 1;
		Params.nvp = 3;
		Params.bmin[0] = -HalfWidth;
		Params.bmin[2] = -HalfDepth;
		Params.bmax[0] = HalfWidth;
		Params.bmax[1] = 2.0f;
		Params.bmax[2] = HalfDepth;
		Params.cs = CellSize;
		Params.ch = 1.0f;
		Params.buildBvTree = true;

		uint8* Data = nullptr;
		int32 DataSize = 0;
		if (!TestTrue(TEXT("Create large diagonal tile"), dtCreateNavMeshData(&Params, &Data, &DataSize)))
		{
			return false;
		}
		dtNavMesh Mesh;
		if (!TestTrue(TEXT("Initialize large tile"), dtStatusSucceed(Mesh.init(Data, DataSize, DT_TILE_FREE_DATA))))
		{
			dtFree(Data);
			return false;
		}
		const dtNavMesh& ReadOnlyMesh = Mesh;
		dtNavMeshQuery Query;
		constexpr int32 NodeLimit = 8;
		if (!TestTrue(TEXT("Initialize query"), dtStatusSucceed(Query.init(&Mesh, NodeLimit))))
		{
			return false;
		}

		const double* Center = Centers[Case];
		const double* Extent = Extents[Case];
		const dtQueryFilter Filter;
		dtPolyRef Ref = 0;
		float Point[3] = {};
		const dtStatus Projection =
			Query.findNearestPolyInTile(ReadOnlyMesh.getTile(0), Center, Extent, &Filter, &Ref, Point);
		if (!TestTrue(TEXT("Tight box intersects the large diagonal surface"), dtStatusSucceed(Projection) && Ref != 0))
		{
			return false;
		}
		TestTrue(TEXT("Projected point remains inside its original box"),
			Point[0] >= Center[0] - Extent[0] && Point[0] <= Center[0] + Extent[0] && Point[2] >= Center[2] - Extent[2]
				&& Point[2] <= Center[2] + Extent[2]);
		TestTrue(TEXT("Projected point is on the triangle"),
			static_cast<double>(Point[0]) * HalfDepth + static_cast<double>(Point[2]) * HalfWidth >= 0.0);
		TestEqual(TEXT("Projected point remains on the floor"), Point[1], 0.0f);
		const FVector Projected(Point[0], Point[1], Point[2]);

		constexpr int32 WaypointCapacity = 3;
		const float Interior[] = {HalfWidth / 2.0f, 0.0f, HalfDepth / 2.0f};
		float Waypoints[WaypointCapacity * 3] = {};
		int32 Count = 0;
		const dtStatus Forward =
			Query.findStraightPath(Point, Interior, &Ref, 1, Waypoints, nullptr, nullptr, &Count, WaypointCapacity);
		if (TestTrue(TEXT("Straight path from the projected start succeeds"), dtStatusSucceed(Forward) && Count == 2))
		{
			TestEqual(TEXT("Straight path preserves the projected start"),
				FVector(Waypoints[0], Waypoints[1], Waypoints[2]), Projected);
		}

		const dtStatus Reverse =
			Query.findStraightPath(Interior, Point, &Ref, 1, Waypoints, nullptr, nullptr, &Count, WaypointCapacity);
		if (TestTrue(TEXT("Straight path to the projected goal succeeds"), dtStatusSucceed(Reverse) && Count == 2))
		{
			TestEqual(TEXT("Straight path preserves the projected goal"),
				FVector(Waypoints[3], Waypoints[4], Waypoints[5]), Projected);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDetourTileAdjacencyLimitTest, "CustomNavigation.Workflow.Detour.TileAdjacencyLimit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDetourTileAdjacencyLimitTest::RunTest(const FString& Parameters)
{
	constexpr int32 LastEncodableCount = 32767;
	constexpr int32 FirstUnencodableCount = LastEncodableCount + 1;
	constexpr int32 VertsPerPoly = 3;
	constexpr int32 PolyStride = 2 * VertsPerPoly;
	constexpr uint16 NoNeighbor = 0xffff;
	const uint16 Vertices[] = {0, 0, 0, 0, 0, 2, 2, 0, 0};
	TArray<uint16> Polygons;
	Polygons.Init(NoNeighbor, FirstUnencodableCount * PolyStride);
	for (int32 Index = 0; Index < FirstUnencodableCount; ++Index)
	{
		uint16* Poly = &Polygons[Index * PolyStride];
		Poly[0] = 0;
		Poly[1] = 1;
		Poly[2] = 2;
	}
	Polygons[VertsPerPoly] = LastEncodableCount - 1;
	TArray<uint16> Flags;
	Flags.Init(1, FirstUnencodableCount);
	TArray<uint8> Areas;
	Areas.Init(0, FirstUnencodableCount);
	dtNavMeshCreateParams Params{};
	Params.verts = Vertices;
	Params.vertCount = VertsPerPoly;
	Params.polys = Polygons.GetData();
	Params.polyFlags = Flags.GetData();
	Params.polyAreas = Areas.GetData();
	Params.polyCount = LastEncodableCount;
	Params.nvp = VertsPerPoly;
	Params.bmax[0] = 2.0f;
	Params.bmax[1] = 2.0f;
	Params.bmax[2] = 2.0f;
	Params.cs = 1.0f;
	Params.ch = 1.0f;

	uint8* Data = nullptr;
	int32 DataSize = 0;
	if (!TestTrue(TEXT("Last encodable polygon count fits"), dtCreateNavMeshData(&Params, &Data, &DataSize)))
	{
		return false;
	}
	dtNavMesh Mesh;
	if (!TestTrue(TEXT("Initialize tile at capacity"), dtStatusSucceed(Mesh.init(Data, DataSize, DT_TILE_FREE_DATA))))
	{
		dtFree(Data);
		return false;
	}
	const dtNavMesh& ReadOnlyMesh = Mesh;
	const dtMeshTile* Tile = ReadOnlyMesh.getTile(0);
	TestEqual(TEXT("Highest internal link keeps its one-based index"), static_cast<int32>(Tile->polys[0].neis[0]),
		LastEncodableCount);

	Polygons[VertsPerPoly] = LastEncodableCount;
	Params.polyCount = FirstUnencodableCount;
	Data = nullptr;
	DataSize = 0;
	const bool bIsCreated = dtCreateNavMeshData(&Params, &Data, &DataSize);
	TestFalse(TEXT("First unencodable polygon count is rejected"), bIsCreated);
	dtFree(Data);
	return true;
}
