// Created by Stalker7274

#include "Tests/CustomNavigationTileTestEnv.h"
#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationTileBuildTimes.h"
#include "Geometry/CustomNavigationHardcodedProvider.h"
#include "Data/Struct/CustomNavigationPathResult.h"
#include "Data/Struct/CustomNavigationTileInfo.h"
#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Build/CustomNavigationTileGrid.h"
#include "HAL/PlatformTime.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavTileTestEnv::FCustomNavTileTestEnv(FAutomationTestBase& InTest)
	: Test(InTest)
	, PathEnv(InTest)
{
}

bool FCustomNavTileTestEnv::Init()
{
	return PathEnv.Init();
}

UCustomNavigationWorldSubsystem& FCustomNavTileTestEnv::GetSubsystem() const
{
	return PathEnv.GetSubsystem();
}

FCustomNavHardcodedGeometryProvider& FCustomNavTileTestEnv::GetProvider() const
{
	return PathEnv.GetProvider();
}

UWorld* FCustomNavTileTestEnv::GetWorld() const
{
	return PathEnv.GetWorld();
}

uint64 FCustomNavTileTestEnv::RequestRegion(
	const FCustomNavRegionKey& Key, const FVector& Center, const bool bTiled) const
{
	return GetSubsystem().RequestRegionBuild(MakeRegionRequest(Key, Center, bTiled));
}

FCustomNavRegionMeshPtr FCustomNavTileTestEnv::BuildRegion(
	const FCustomNavRegionKey& Key, const FVector& Center, const bool bTiled) const
{
	return BuildRegion(MakeRegionRequest(Key, Center, bTiled));
}

FCustomNavRegionMeshPtr FCustomNavTileTestEnv::BuildRegion(const FCustomNavRegionRequest& Request) const
{
	const FString Name = Request.Key.ToString();
	const uint64 Revision = GetSubsystem().RequestRegionBuild(Request);
	if (!Test.TestTrue(FString::Printf(TEXT("%s: request accepted"), *Name), Revision > 0))
	{
		return nullptr;
	}
	BuildUntilIdle();
	const FCustomNavRegionMeshPtr Mesh = GetSubsystem().GetPublishedRegion(Request.Key);
	Test.TestTrue(FString::Printf(TEXT("%s: published"), *Name), Mesh.IsValid());
	return Mesh;
}

FCustomNavTileBuildTimes FCustomNavTileTestEnv::BuildUntilIdle() const
{
	FCustomNavTileBuildTimes Times;
	const int32 JobsBefore = GetSubsystem().GetLaunchedJobCount();
	for (int32 Pass = 0; Pass < MaxSchedulerPasses && HasBuildWork(); ++Pass)
	{
		const double FlushStart = FPlatformTime::Seconds();
		Flush();
		const double RunStart = FPlatformTime::Seconds();
		RunJobs();
		const double RunEnd = FPlatformTime::Seconds();
		Times.FlushMs += (RunStart - FlushStart) * MillisecondsPerSecond;
		Times.RunMs += (RunEnd - RunStart) * MillisecondsPerSecond;
		++Times.Passes;
	}
	Times.Jobs = GetSubsystem().GetLaunchedJobCount() - JobsBefore;
	Test.TestFalse(TEXT("Builds settle within the pass limit"), HasBuildWork());
	return Times;
}

void FCustomNavTileTestEnv::Flush() const
{
	GetSubsystem().FlushPendingBuilds();
}

void FCustomNavTileTestEnv::RunJobs() const
{
	PathEnv.RunJobs();
}

void FCustomNavTileTestEnv::AddFloor(const FVector& Center, const double HalfSize) const
{
	GetProvider().AddPlane(Center, FVector2D(HalfSize));
}

FBox FCustomNavTileTestEnv::AddObstacle(const FVector& Center, const FVector2D& HalfExtent) const
{
	const FBox Obstacle(Center - FVector(HalfExtent.X, HalfExtent.Y, 0.0),
		Center + FVector(HalfExtent.X, HalfExtent.Y, ObstacleHeight));
	GetProvider().AddBox(Obstacle);
	return Obstacle;
}

FCustomNavBuildSettings FCustomNavTileTestEnv::MakeSettings(const bool bTiled)
{
	FCustomNavBuildSettings Settings;
	Settings.CellSize = CellSize;
	Settings.bBuildTiles = bTiled;
	Settings.TileSizeCells = TileSizeCells;
	return Settings;
}

FCustomNavRegionRequest FCustomNavTileTestEnv::MakeRegionRequest(
	const FCustomNavRegionKey& Key, const FVector& Center, const bool bTiled)
{
	FCustomNavRegionRequest Request;
	Request.Key = Key;
	Request.WorldBounds = MakeRegionBounds(Center);
	Request.Settings = MakeSettings(bTiled);
	return Request;
}

FBox FCustomNavTileTestEnv::MakeRegionBounds(const FVector& Center)
{
	const FVector Min(-TileSize, -TileSize, RegionMinZ);
	const FVector Max(TileSize, TileSize, RegionMaxZ);
	return FBox(Center + Min, Center + Max);
}

FBox FCustomNavTileTestEnv::GetTileBounds(const FVector& Center, const FIntPoint& Coord)
{
	const FBox Region = MakeRegionBounds(Center);
	const FVector Min(Region.Min.X + Coord.X * TileSize, Region.Min.Y + Coord.Y * TileSize, Region.Min.Z);
	const FVector Max(Min.X + TileSize, Min.Y + TileSize, Region.Max.Z);
	return FBox(Min, Max);
}

FVector FCustomNavTileTestEnv::GetTileCenter(const FVector& Center, const FIntPoint& Coord)
{
	const FVector TileCenter = GetTileBounds(Center, Coord).GetCenter();
	return FVector(TileCenter.X, TileCenter.Y, Center.Z);
}

int32 FCustomNavTileTestEnv::GetTileIndex(const FIntPoint& Coord)
{
	return Coord.Y * TilesPerAxis + Coord.X;
}

FBox FCustomNavTileTestEnv::MakeRouteCheck(const FBox& Obstacle)
{
	return Obstacle.ExpandBy(FVector(0.0, 0.0, ObstacleHeight));
}

void FCustomNavTileTestEnv::TestDirtyTiles(
	const FString& What, const FCustomNavRegionKey& Key, const TArray<FIntPoint>& Expected) const
{
	const TArray<FIntPoint> Dirty = GetSubsystem().GetRegionStatus(Key).DirtyTiles;
	Test.TestEqual(*FString::Printf(TEXT("%s: dirty tile count"), *What), Dirty.Num(), Expected.Num());
	if (Dirty.Num() != Expected.Num())
	{
		return;
	}
	for (int32 Index = 0; Index < Dirty.Num(); ++Index)
	{
		Test.TestEqual(*FString::Printf(TEXT("%s: dirty tile %d"), *What, Index), Dirty[Index], Expected[Index]);
	}
}

void FCustomNavTileTestEnv::TestRebuiltTiles(
	const FString& What, const FCustomNavRegionMesh& Mesh, const TArray<FIntPoint>& Expected) const
{
	Test.TestEqual(*FString::Printf(TEXT("%s: rebuilt tile count"), *What), Mesh.NumRebuiltTiles(), Expected.Num());
	for (const FCustomNavTileInfo& Info : Mesh.Tiles)
	{
		Test.TestEqual(*FString::Printf(TEXT("%s: tile %s rebuilt"), *What, *Info.Coord.ToString()),
			static_cast<bool>(Info.bRebuilt), Expected.Contains(Info.Coord));
	}
}

void FCustomNavTileTestEnv::TestTileLayout(
	const FString& What, const FCustomNavRegionMesh& Mesh, const FVector& Center) const
{
	if (!Test.TestEqual(*FString::Printf(TEXT("%s: one entry per tile"), *What), Mesh.Tiles.Num(), NumTiles))
	{
		return;
	}
	int32 FirstPoly = 0;
	for (int32 Index = 0; Index < Mesh.Tiles.Num(); ++Index)
	{
		const FCustomNavTileInfo& Info = Mesh.Tiles[Index];
		const FIntPoint Expected(Index % TilesPerAxis, Index / TilesPerAxis);
		const FBox Core = GetTileBounds(Center, Expected);
		Test.TestEqual(*FString::Printf(TEXT("%s: tile %d coordinates"), *What, Index), Info.Coord, Expected);
		Test.TestTrue(*FString::Printf(TEXT("%s: tile %d core bounds"), *What, Index),
			Info.CoreBounds.Min.Equals(Core.Min, CoreTolerance) && Info.CoreBounds.Max.Equals(Core.Max, CoreTolerance));
		const FBox Allowed = Core.ExpandBy(FVector(CoreTolerance, CoreTolerance, 0.0));
		Test.TestEqual(*FString::Printf(TEXT("%s: tile %d polygons inside its core"), *What, Index),
			CountVerticesOutside(Mesh, FirstPoly, Info.NumPolygons, Allowed), 0);
		FirstPoly += Info.NumPolygons;
	}
	Test.TestEqual(
		*FString::Printf(TEXT("%s: polygons are the tiles' polygons"), *What), FirstPoly, Mesh.NumPolygons());
}

void FCustomNavTileTestEnv::TestRouteBothWays(
	const FString& What, const FCustomNavRegionKey& Key, const FVector& Start, const FVector& Goal) const
{
	TestRoute(FString::Printf(TEXT("%s, forward"), *What), Key, Start, Goal);
	TestRoute(FString::Printf(TEXT("%s, backward"), *What), Key, Goal, Start);
}

void FCustomNavTileTestEnv::TestGridRejected(
	FAutomationTestBase& Test, const FString& What, const FBox& RegionBounds, const FCustomNavBuildSettings& Settings)
{
	FCustomNavDiagnostics Diagnostics;
	const FCustomNavTileGrid Grid = FCustomNavTileGrid::Make(RegionBounds, Settings, Diagnostics);
	Test.TestFalse(*FString::Printf(TEXT("%s: grid refused"), *What), Grid.IsValid());
	Test.TestTrue(*FString::Printf(TEXT("%s: InvalidTileGrid reported (%s)"), *What, *Diagnostics.ToString()),
		Diagnostics.Contains(ECustomNavDiagnosticCode::InvalidTileGrid));
}

void FCustomNavTileTestEnv::TestRoute(
	const FString& What, const FCustomNavRegionKey& Key, const FVector& Start, const FVector& Goal) const
{
	const FCustomNavPathRequest Request = FCustomNavPathTestEnv::MakePathRequest(Key, Start, Goal);
	const FCustomNavPathResult Result = GetSubsystem().FindPath(Request);
	FCustomNavPathTestChecks::TestCompleteRoute(Test, What, Result, Request);
	Test.TestEqual(*FString::Printf(TEXT("%s: published revision"), *What), Result.Revision,
		GetSubsystem().GetRegionStatus(Key).PublishedRevision);
}

bool FCustomNavTileTestEnv::HasBuildWork() const
{
	return GetSubsystem().NumPendingRegions() > 0 || GetSubsystem().IsBuildRunning();
}

int32 FCustomNavTileTestEnv::CountVerticesOutside(
	const FCustomNavRegionMesh& Mesh, const int32 FirstPoly, const int32 NumPolys, const FBox& Bounds)
{
	const int32 EndPoly = FMath::Min(FirstPoly + NumPolys, Mesh.NumPolygons());
	int32 Outside = 0;
	for (int32 Poly = FirstPoly; Poly < EndPoly; ++Poly)
	{
		for (int32 Corner = Mesh.PolyOffsets[Poly]; Corner < Mesh.PolyOffsets[Poly + 1]; ++Corner)
		{
			const FVector& Vertex = Mesh.PolyVertices[Mesh.PolyIndices[Corner]];
			Outside += Bounds.IsInsideOrOnXY(Vertex) ? 0 : 1;
		}
	}
	return Outside;
}

#endif
