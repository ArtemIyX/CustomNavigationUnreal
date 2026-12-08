#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationPathTestEnv.h"
#include "Navigation/CustomNavigationHardcodedProvider.h"
#include "Navigation/CustomNavigationPathResult.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "DetourAlloc.h"
#include "DetourNavMesh.h"
#include "DetourNavMeshBuilder.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavDetourDetailOffsetTest,
	"CustomNavigation.Workflow.Detour.DetailVertexOffsets", FCustomNavPathTestEnv::Flags)

bool FCustomNavDetourDetailOffsetTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavRecast;

	constexpr int32 BaseCount = 3;
	constexpr int32 ExtraCount = 100;
	constexpr int32 DetailCount = BaseCount + ExtraCount;
	constexpr int32 FirstHighOffsetPoly = TNumericLimits<uint16>::Max() / ExtraCount + 1;
	constexpr int32 PolyCount = FirstHighOffsetPoly + 1;
	constexpr uint16 NoNeighbor = TNumericLimits<uint16>::Max();
	constexpr float CellSize = 2.0f;
	constexpr float CellHeight = 10.0f;
	constexpr float ExtraHeight = 20.0f;

	TArray<uint16> Vertices;
	TArray<uint16> Polys;
	TArray<uint16> Flags;
	TArray<uint8> Areas;
	TArray<uint32> DetailMeshes;
	TArray<float> DetailVerts;
	TArray<uint8> DetailTris;
	Vertices.Reserve(PolyCount * BaseCount * 3);
	Polys.Reserve(PolyCount * BaseCount * 2);
	Flags.Init(1, PolyCount);
	Areas.Init(0, PolyCount);
	DetailMeshes.Reserve(PolyCount * 4);
	DetailVerts.Reserve(PolyCount * DetailCount * 3);
	DetailTris.Reserve(PolyCount * 4);
	for (int32 PolyIndex = 0; PolyIndex < PolyCount; ++PolyIndex)
	{
		const uint16 Base = static_cast<uint16>(PolyIndex * BaseCount);
		const float BaseX = Base * CellSize;
		Vertices.Append({Base, 0, 0, Base, 0, 1, static_cast<uint16>(Base + 1), 0, 0});
		Polys.Append(
			{Base, static_cast<uint16>(Base + 1), static_cast<uint16>(Base + 2), NoNeighbor, NoNeighbor, NoNeighbor});
		DetailMeshes.Append(
			{static_cast<uint32>(PolyIndex * DetailCount), DetailCount, static_cast<uint32>(PolyIndex), 1});
		DetailVerts.Append({BaseX, CellHeight, 0.0f, BaseX, CellHeight, CellSize, BaseX + CellSize, CellHeight, 0.0f});
		for (int32 ExtraIndex = 0; ExtraIndex < ExtraCount; ++ExtraIndex)
		{
			DetailVerts.Append({BaseX, ExtraHeight + PolyIndex, 0.0f});
		}
		DetailTris.Append({0, 1, 2, 0});
	}

	dtNavMeshCreateParams Params{};
	Params.verts = Vertices.GetData();
	Params.vertCount = PolyCount * BaseCount;
	Params.polys = Polys.GetData();
	Params.polyFlags = Flags.GetData();
	Params.polyAreas = Areas.GetData();
	Params.polyCount = PolyCount;
	Params.nvp = BaseCount;
	Params.detailMeshes = DetailMeshes.GetData();
	Params.detailVerts = DetailVerts.GetData();
	Params.detailVertsCount = PolyCount * DetailCount;
	Params.detailTris = DetailTris.GetData();
	Params.detailTriCount = PolyCount;
	Params.bmax[0] = PolyCount * BaseCount * CellSize;
	Params.bmax[1] = ExtraHeight + PolyCount;
	Params.bmax[2] = CellSize;
	Params.cs = CellSize;
	Params.ch = CellHeight;
	Params.buildBvTree = true;

	uint8* Data = nullptr;
	int32 DataSize = 0;
	if (!TestTrue(TEXT("Serialize detail vertices"), dtCreateNavMeshData(&Params, &Data, &DataSize)))
	{
		return false;
	}
	dtNavMesh Mesh;
	if (!TestTrue(
			TEXT("Load serialized detail vertices"), dtStatusSucceed(Mesh.init(Data, DataSize, DT_TILE_FREE_DATA))))
	{
		dtFree(Data);
		return false;
	}
	const dtNavMesh& LoadedMesh = Mesh;
	const dtMeshTile* Tile = LoadedMesh.getTile(0);
	constexpr uint32 HighOffset = FirstHighOffsetPoly * ExtraCount;
	constexpr uint32 OldWrapOffset = HighOffset % (TNumericLimits<uint16>::Max() + 1u);
	TestEqual(TEXT("All extra detail vertices were allocated"), Tile->header->detailVertCount, PolyCount * ExtraCount);
	TestEqual(TEXT("Polygon keeps its full-width detail offset"), Tile->detailMeshes[FirstHighOffsetPoly].vertBase,
		HighOffset);
	TestEqual(TEXT("Early detail data was preserved"), Tile->detailVerts[OldWrapOffset * 3 + 1], ExtraHeight);
	TestEqual(
		TEXT("Late detail data was copied"), Tile->detailVerts[HighOffset * 3 + 1], ExtraHeight + FirstHighOffsetPoly);
	TestEqual(TEXT("BV tree covers the stored base floor"), Tile->bvTree[0].bmin[1], static_cast<uint16>(0));
	TestTrue(TEXT("BV tree also covers the retained detail vertices"),
		Tile->bvTree[0].bmax[1] * CellSize >= ExtraHeight + FirstHighOffsetPoly);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavDetourDetailBoundsTest, "CustomNavigation.Path.DetourDetailBounds", FCustomNavPathTestEnv::Flags)

bool FCustomNavDetourDetailBoundsTest::RunTest(const FString& Parameters)
{
	constexpr double HalfTileSize = 80.0;
	constexpr double HalfTileHeight = 40.0;
	constexpr double HalfFloorSize = 70.0;
	constexpr double EndpointOffset = 20.0;
	constexpr double ProjectionHalfExtent = 0.25;

	FCustomNavPathTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}

	Env.GetProvider().AddPlane(FVector::ZeroVector, FVector2D(HalfFloorSize));
	FCustomNavRegionRequest Region;
	Region.Key = FCustomNavRegionKey(TEXT("DetailBounds"), TEXT("Walk"));
	Region.WorldBounds = FBox::BuildAABB(FVector::ZeroVector, FVector(HalfTileSize, HalfTileSize, HalfTileHeight));
	Region.Settings.CellSize = 2.0f;
	Region.Settings.CellHeight = 10.0f;
	Region.Settings.AgentHeight = 40.0f;
	Region.Settings.AgentRadius = 0.0f;
	Region.Settings.AgentMaxClimb = 0.0f;
	Region.Settings.bBuildDetailMesh = true;

	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const uint64 Revision = Subsystem.RequestRegionBuild(Region);
	Env.BuildUntilIdle();
	const FCustomNavRegionMeshPtr Mesh = Subsystem.GetPublishedRegion(Region.Key);
	if (!TestTrue(TEXT("Published region contains base and detail meshes"),
			Mesh.IsValid() && !Mesh->PolyVertices.IsEmpty() && !Mesh->DetailVertices.IsEmpty()))
	{
		return false;
	}

	const double SurfaceHeight = Mesh->PolyVertices[0].Z;
	TestTrue(TEXT("Recast detail input is raised above the base floor"),
		Mesh->DetailVertices[0].Z - SurfaceHeight > ProjectionHalfExtent);
	FCustomNavPathRequest Request = FCustomNavPathTestEnv::MakePathRequest(
		Region.Key, FVector(-EndpointOffset, 0.0, SurfaceHeight), FVector(EndpointOffset, 0.0, SurfaceHeight));
	Request.ProjectionExtent = FVector(ProjectionHalfExtent);

	const FCustomNavPathResult Result = Subsystem.FindPath(Request);
	FCustomNavPathTestChecks::TestCompleteRoute(
		*this, TEXT("Tight projection on stored Detour floor"), Result, Request);
	TestEqual(TEXT("Searched the published detail-enabled revision"), Result.Revision, Revision);
	return true;
}

#endif
