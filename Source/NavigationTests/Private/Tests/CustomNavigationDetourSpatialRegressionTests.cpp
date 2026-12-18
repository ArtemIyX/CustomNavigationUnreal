#include "Misc/AutomationTest.h"
#include "Detour/DetourAlloc.h"
#include "Detour/DetourNavMesh.h"
#include "Detour/DetourNavMeshBuilder.h"
#include "Detour/DetourNavMeshQuery.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace CustomNavRecast;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavNearestFloorRegressionTest,
	"CustomNavigation.Detour.Projection.NearestFloorWithinClimb",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCustomNavNearestFloorRegressionTest::RunTest(const FString& Parameters)
{
	const uint16 Vertices[] = {0, 0, 0, 0, 0, 4, 4, 0, 4, 4, 0, 0, 0, 1, 0, 0, 1, 4, 4, 1, 4, 4, 1, 0};
	constexpr uint16 Wall = 0xffff;
	const uint16 Polygons[] = {0, 1, 2, 3, Wall, Wall, Wall, Wall, 4, 5, 6, 7, Wall, Wall, Wall, Wall};
	const uint16 Flags[] = {1, 1};
	const uint8 Areas[] = {0, 0};
	dtNavMeshCreateParams Params{};
	Params.verts = Vertices;
	Params.vertCount = 8;
	Params.polys = Polygons;
	Params.polyFlags = Flags;
	Params.polyAreas = Areas;
	Params.polyCount = 2;
	Params.nvp = 4;
	Params.bmax[0] = 4.f;
	Params.bmax[1] = 2.f;
	Params.bmax[2] = 4.f;
	Params.cs = 1.f;
	Params.ch = 1.f;
	Params.walkableClimb = 1.f;
	Params.buildBvTree = true;
	uint8* Data = nullptr;
	int32 DataSize = 0;
	if (!TestTrue(TEXT("Create stacked mesh"), dtCreateNavMeshData(&Params, &Data, &DataSize)))
	{
		return false;
	}
	dtNavMesh Mesh;
	if (!TestTrue(TEXT("Initialize stacked mesh"), dtStatusSucceed(Mesh.init(Data, DataSize, DT_TILE_FREE_DATA))))
	{
		dtFree(Data);
		return false;
	}
	dtNavMeshQuery Query;
	if (!TestTrue(TEXT("Initialize query"), dtStatusSucceed(Query.init(&Mesh, 8))))
	{
		return false;
	}
	double Center[] = {2.0, 0.75, 2.0};
	const double Extents[] = {1.0, 1.0, 1.0};
	dtQueryFilter Filter;
	dtPolyRef Ref = 0;
	double Point[3] = {};
	float Route[3] = {};
	TestTrue(
		TEXT("Project"), dtStatusSucceed(Query.findNearestPolyPrecise(Center, Extents, &Filter, &Ref, Point, Route)));
	TestTrue(TEXT("Upper floor is nearest"), Ref != 0 && FMath::IsNearlyEqual(Point[1], 1.0));
	Center[1] = 0.25;
	TestTrue(TEXT("Project near lower floor"),
		dtStatusSucceed(Query.findNearestPolyPrecise(Center, Extents, &Filter, &Ref, Point, Route)));
	TestTrue(TEXT("Lower floor is nearest"), Ref != 0 && FMath::IsNearlyEqual(Point[1], 0.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavCostPortalRegressionTest,
	"CustomNavigation.Detour.Reachability.AlternatePortals",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCustomNavCostPortalRegressionTest::RunTest(const FString& Parameters)
{
	const uint16 Vertices[] = {0, 0, 0, 0, 0, 1, 1, 0, 1, 1, 0, 0, 2, 0, 0, 2, 0, 1, 1, 0, 2, 0, 0, 2, 2, 0, 2};
	constexpr uint16 Wall = 0xffff;
	const uint16 Polygons[] = {0, 1, 2, 3, Wall, 2, 1, Wall, 3, 2, 5, 4, 0, 3, Wall, Wall, 1, 7, 6, 2, Wall, Wall, 3, 0,
		2, 6, 8, 5, 2, Wall, Wall, 1};
	const uint16 Flags[] = {1, 1, 1, 1};
	const uint8 Areas[] = {0, 1, 0, 0};
	dtNavMeshCreateParams Params{};
	Params.verts = Vertices;
	Params.vertCount = 9;
	Params.polys = Polygons;
	Params.polyFlags = Flags;
	Params.polyAreas = Areas;
	Params.polyCount = 4;
	Params.nvp = 4;
	Params.bmax[0] = 2.f;
	Params.bmax[1] = 2.f;
	Params.bmax[2] = 2.f;
	Params.cs = 1.f;
	Params.ch = 1.f;
	Params.walkableClimb = 1.f;
	Params.buildBvTree = true;
	uint8* Data = nullptr;
	int32 DataSize = 0;
	if (!TestTrue(TEXT("Create loop mesh"), dtCreateNavMeshData(&Params, &Data, &DataSize)))
	{
		return false;
	}
	dtNavMesh Mesh;
	if (!TestTrue(TEXT("Initialize loop mesh"), dtStatusSucceed(Mesh.init(Data, DataSize, DT_TILE_FREE_DATA))))
	{
		dtFree(Data);
		return false;
	}
	dtNavMeshQuery Query;
	if (!TestTrue(TEXT("Initialize query"), dtStatusSucceed(Query.init(&Mesh, 32))))
	{
		return false;
	}
	const dtNavMesh& ReadOnlyMesh = Mesh;
	const dtPolyRef StartRef = Mesh.getPolyRefBase(ReadOnlyMesh.getTile(0));
	const dtPolyRef TargetRef = StartRef | 3;
	const float Start[] = {0.9f, 0.f, 0.2f};
	dtQueryFilter Filter;
	Filter.setAreaCost(1, 3.f);
	dtPolyRef Refs[8] = {};
	float Costs[8] = {};
	float Positions[24] = {};
	dtCostSearchResult Search{};
	Search.resultRef = Refs;
	Search.resultCost = Costs;
	Search.resultPos = Positions;
	Search.maxResult = 8;
	Search.maxNodes = 32;
	const float Budget = 3.f;
	const dtStatus Status = Query.findPolysWithinCost(StartRef, Start, Budget, &Filter, &Search);
	TestTrue(TEXT("Search completes"), dtStatusSucceed(Status) && !dtStatusDetail(Status, DT_OUT_OF_NODES));
	bool bFoundTarget = false;
	for (int32 Index = 0; Index < Search.resultCount; ++Index)
	{
		if (Refs[Index] == TargetRef)
		{
			bFoundTarget = true;
			const float Expected = FMath::Sqrt(0.8f * 0.8f + 0.4f * 0.4f) + FMath::Sqrt(0.5f);
			TestTrue(TEXT("Cost uses the upper portal"), FMath::IsNearlyEqual(Costs[Index], Expected, 0.001f));
			TestTrue(
				TEXT("Position is on the upper portal"), FMath::IsNearlyEqual(Positions[Index * 3], 1.f)
															 && FMath::IsNearlyEqual(Positions[Index * 3 + 2], 1.5f));
		}
	}
	TestTrue(TEXT("Target is within budget"), bFoundTarget);
	Search.maxNodes = 4;
	const dtStatus Limited = Query.findPolysWithinCost(StartRef, Start, Budget, &Filter, &Search);
	TestTrue(TEXT("Search limit reports truncation"), dtStatusDetail(Limited, DT_OUT_OF_NODES));
	Search.maxNodes = 32;
	Search.maxResult = 1;
	const dtStatus OutputLimited = Query.findPolysWithinCost(StartRef, Start, Budget, &Filter, &Search);
	TestTrue(TEXT("Output limit reports truncation"), dtStatusDetail(OutputLimited, DT_BUFFER_TOO_SMALL));
	return true;
}

#endif
