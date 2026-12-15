#include "Tests/CustomNavigationRuntimeBenchmark.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Data/Struct/CustomNavigationPathRequest.h"
#include "Query/CustomNavigationDetourMesh.h"
#include "HAL/PlatformTime.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMeshQuery.h"
THIRD_PARTY_INCLUDES_END

#if WITH_DEV_AUTOMATION_TESTS

using namespace CustomNavRecast;

class FCustomNavPathPhaseExperiment
{
public:
	[[nodiscard]] static bool Run(FAutomationTestBase& Test, const FCustomNavRegionMesh& Region, int32 Side);

private:
	class FProjection
	{
	public:
		dtPolyRef Ref = 0;
		double Precise[3] = {};
		float Route[3] = {};
	};

	static constexpr int32 Samples = 4096;
	static constexpr int32 Warmup = 128;

	[[nodiscard]] static FVector Perturb(const FVector& Point, int32 Sample, int32 XStride, int32 ZStride);
	[[nodiscard]] static dtStatus Project(const dtNavMeshQuery& Query, const dtQueryFilter& Filter,
		const FVector& Center, const FVector& Extent, const dtMeshTile* Tile, FProjection& Out);
	[[nodiscard]] static const dtMeshTile* FindTile(const dtNavMesh& Mesh, const FVector& Center);
	[[nodiscard]] static bool HasSingleOverlap(
		const dtNavMesh& Mesh, const dtMeshTile& Expected, const FVector& Center, const FVector& Extent);
	static void Report(FAutomationTestBase& Test, int32 Side, const TCHAR* Metric, TArray<double>& Times);
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPathPhaseExperimentTest, "NavigationBenchmarks.PathPhases", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavPathPhaseExperimentTest::RunTest(const FString& Parameters)
{
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	constexpr int32 Sides[] = {2, 16};
	for (const int32 Side : Sides)
	{
		const FCustomNavRegionMeshPtr Region = Env.BuildRegion(FCustomNavRuntimeBenchmark::MakeScene(Side));
		if (!Region.IsValid() || !FCustomNavPathPhaseExperiment::Run(*this, *Region, Side))
		{
			return false;
		}
	}
	return true;
}

bool FCustomNavPathPhaseExperiment::Run(FAutomationTestBase& Test, const FCustomNavRegionMesh& Region, const int32 Side)
{
	const FCustomNavDetourMesh& Detour = *Region.DetourMesh;
	const dtNavMesh& Mesh = Detour.GetNavMesh();
	const FCustomNavPathRequest Request;
	const FCustomNavPathLimits& Limits = Request.Limits;
	dtNavMeshQuery Query;
	dtQueryFilter Filter;
	Filter.setIncludeFlags(FCustomNavDetourMesh::WalkablePolyFlag);
	if (!Test.TestTrue(TEXT("Initialize Detour query"), dtStatusSucceed(Query.init(&Mesh, Limits.MaxSearchNodes))))
	{
		return false;
	}
	const FVector& Extent = Request.ProjectionExtent;
	const FVector LocalExtent(Extent.X, Extent.Z, Extent.Y);
	constexpr double HalfTile = FCustomNavTileTestEnv::TileSize / 2.0;
	const double StartAxis = HalfTile - Detour.GetOrigin().X;
	const double GoalAxis = (Side - 0.5) * FCustomNavTileTestEnv::TileSize - Detour.GetOrigin().X;
	const FVector Start(StartAxis, -Detour.GetOrigin().Z, StartAxis);
	const FVector Goal(GoalAxis, -Detour.GetOrigin().Z, GoalAxis);
	TArray<dtPolyRef> Corridor;
	Corridor.SetNumUninitialized(Limits.MaxCorridorPolygons);
	TArray<FVector3f> Points;
	Points.SetNumUninitialized(Limits.MaxWaypoints + 1);
	TArray<double> Init, WholeProjection, TileProjection, Search, Funnel;
	for (int32 Index = 0; Index < Warmup + Samples; ++Index)
	{
		const FVector Src = Perturb(Start, Index, 7, 23);
		const FVector Dst = Perturb(Goal, Index, 13, 37);
		const dtMeshTile* const SrcTile = FindTile(Mesh, Src);
		const dtMeshTile* const DstTile = FindTile(Mesh, Dst);
		if (!SrcTile || !DstTile)
		{
			Test.AddError(TEXT("Fixture endpoint's tile was not present"));
			return false;
		}

		FProjection WholeStart, WholeGoal, LocalStart, LocalGoal;
		const double BeforeInit = FPlatformTime::Seconds();
		const dtStatus InitStatus = Query.init(&Mesh, Limits.MaxSearchNodes);
		const double AfterInit = FPlatformTime::Seconds();
		dtStatus SrcStatus;
		dtStatus DstStatus;
		dtStatus LocalSrcStatus;
		dtStatus LocalDstStatus;
		double WholeTime;
		double TileTime;
		if (Index % 2 == 0)
		{
			SrcStatus = Project(Query, Filter, Src, LocalExtent, nullptr, WholeStart);
			DstStatus = Project(Query, Filter, Dst, LocalExtent, nullptr, WholeGoal);
			const double AfterWhole = FPlatformTime::Seconds();
			LocalSrcStatus = Project(Query, Filter, Src, LocalExtent, FindTile(Mesh, Src), LocalStart);
			LocalDstStatus = Project(Query, Filter, Dst, LocalExtent, FindTile(Mesh, Dst), LocalGoal);
			TileTime = FPlatformTime::Seconds() - AfterWhole;
			WholeTime = AfterWhole - AfterInit;
		}
		else
		{
			LocalSrcStatus = Project(Query, Filter, Src, LocalExtent, FindTile(Mesh, Src), LocalStart);
			LocalDstStatus = Project(Query, Filter, Dst, LocalExtent, FindTile(Mesh, Dst), LocalGoal);
			const double AfterTile = FPlatformTime::Seconds();
			SrcStatus = Project(Query, Filter, Src, LocalExtent, nullptr, WholeStart);
			DstStatus = Project(Query, Filter, Dst, LocalExtent, nullptr, WholeGoal);
			WholeTime = FPlatformTime::Seconds() - AfterTile;
			TileTime = AfterTile - AfterInit;
		}

		// Certification is outside the timings. The fixture uses exactly one candidate tile for each endpoint.
		if (!dtStatusSucceed(InitStatus) || !WholeStart.Ref || !WholeGoal.Ref || SrcStatus != LocalSrcStatus
			|| DstStatus != LocalDstStatus || WholeStart.Ref != LocalStart.Ref || WholeGoal.Ref != LocalGoal.Ref
			|| FMemory::Memcmp(WholeStart.Precise, LocalStart.Precise, sizeof(WholeStart.Precise))
			|| FMemory::Memcmp(WholeGoal.Precise, LocalGoal.Precise, sizeof(WholeGoal.Precise))
			|| FMemory::Memcmp(WholeStart.Route, LocalStart.Route, sizeof(WholeStart.Route))
			|| FMemory::Memcmp(WholeGoal.Route, LocalGoal.Route, sizeof(WholeGoal.Route))
			|| !HasSingleOverlap(Mesh, *SrcTile, Src, LocalExtent)
			|| !HasSingleOverlap(Mesh, *DstTile, Dst, LocalExtent))
		{
			Test.AddError(TEXT("Precise single-tile projection diverged from the full scan"));
			return false;
		}

		int32 CorridorSize = 0;
		int32 NumPoints = 0;
		float RouteEnd[3] = {};
		const double BeforeSearch = FPlatformTime::Seconds();
		const dtStatus Searched = Query.findPathToClosestReachable(WholeStart.Ref, WholeGoal.Ref, WholeStart.Route,
			WholeGoal.Route, &Filter, Corridor.GetData(), &CorridorSize, Corridor.Num(), RouteEnd);
		const double AfterSearch = FPlatformTime::Seconds();
		const dtStatus Funneled = Query.findStraightPath(WholeStart.Route, RouteEnd, Corridor.GetData(), CorridorSize,
			&Points[0].X, nullptr, nullptr, &NumPoints, Points.Num());
		const double AfterFunnel = FPlatformTime::Seconds();
		if (Searched != DT_SUCCESS || Funneled != DT_SUCCESS || NumPoints <= 0)
		{
			Test.AddError(TEXT("Phase experiment route was incomplete"));
			return false;
		}
		if (Index >= Warmup)
		{
			Init.Add(AfterInit - BeforeInit);
			WholeProjection.Add(WholeTime);
			TileProjection.Add(TileTime);
			Search.Add(AfterSearch - BeforeSearch);
			Funnel.Add(AfterFunnel - AfterSearch);
		}
	}
	Report(Test, Side, TEXT("init"), Init);
	Report(Test, Side, TEXT("projection_scan"), WholeProjection);
	Report(Test, Side, TEXT("projection_tile_lookup"), TileProjection);
	Report(Test, Side, TEXT("corridor"), Search);
	Report(Test, Side, TEXT("funnel"), Funnel);
	return true;
}

FVector FCustomNavPathPhaseExperiment::Perturb(
	const FVector& Point, const int32 Sample, const int32 XStride, const int32 ZStride)
{
	constexpr int32 Residues = 67;
	constexpr int32 Half = Residues / 2;
	const int32 X = (Sample * XStride) % Residues - Half;
	const int32 Z = ((Sample / Residues) * ZStride) % Residues - Half;
	return Point + FVector(X, 0, Z);
}

const dtMeshTile* FCustomNavPathPhaseExperiment::FindTile(const dtNavMesh& Mesh, const FVector& Center)
{
	const float Position[] = {static_cast<float>(Center.X), static_cast<float>(Center.Y), static_cast<float>(Center.Z)};
	int X = 0;
	int Y = 0;
	Mesh.calcTileLoc(Position, &X, &Y);
	return Mesh.getTileAt(X, Y, 0);
}

bool FCustomNavPathPhaseExperiment::HasSingleOverlap(
	const dtNavMesh& Mesh, const dtMeshTile& Expected, const FVector& Center, const FVector& Extent)
{
	for (int Index = 0; Index < Mesh.getMaxTiles(); ++Index)
	{
		const dtMeshTile* const Tile = Mesh.getTile(Index);
		if (Tile && Tile->header && Tile != &Expected && Tile->header->bmin[0] <= Center.X + Extent.X
			&& Center.X - Extent.X <= Tile->header->bmax[0] && Tile->header->bmin[2] <= Center.Z + Extent.Z
			&& Center.Z - Extent.Z <= Tile->header->bmax[2])
		{
			return false;
		}
	}
	return true;
}

dtStatus FCustomNavPathPhaseExperiment::Project(const dtNavMeshQuery& Query, const dtQueryFilter& Filter,
	const FVector& Center, const FVector& Extent, const dtMeshTile* Tile, FProjection& Out)
{
	const double Position[] = {Center.X, Center.Y, Center.Z};
	const double HalfExtent[] = {Extent.X, Extent.Y, Extent.Z};
	return Tile
			 ? Query.findNearestPolyInTilePrecise(Tile, Position, HalfExtent, &Filter, &Out.Ref, Out.Precise, Out.Route)
			 : Query.findNearestPolyPrecise(Position, HalfExtent, &Filter, &Out.Ref, Out.Precise, Out.Route);
}

void FCustomNavPathPhaseExperiment::Report(
	FAutomationTestBase& Test, const int32 Side, const TCHAR* Metric, TArray<double>& Times)
{
	Times.Sort();
	double Total = 0.0;
	for (const double T : Times)
	{
		Total += T;
	}
	constexpr double Microseconds = 1000000.0;
	Test.AddInfo(FString::Printf(TEXT("NAVPHASE side=%d samples=%d metric=%s mean_us=%.4f p50_us=%.4f p95_us=%.4f"),
		Side, Times.Num(), Metric, Total / Times.Num() * Microseconds, Times[Times.Num() / 2] * Microseconds,
		Times[FMath::CeilToInt(0.95 * Times.Num()) - 1] * Microseconds));
}

#endif
