// Created by Stalker7274

#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"

#if WITH_DEV_AUTOMATION_TESTS

const FIntPoint FCustomNavResidencyTestScene::RowSize(RowTiles, 1);
const FIntPoint FCustomNavResidencyTestScene::West(0, 0);
const FIntPoint FCustomNavResidencyTestScene::Middle(1, 0);
const FIntPoint FCustomNavResidencyTestScene::East(2, 0);

FVector FCustomNavResidencyTestScene::MakeRowOrigin(const FVector& Center)
{
	return Center - FVector(TileSize * RowTiles / 2.0, TileSize / 2.0, 0.0);
}

FCustomNavRegionBuildRequest FCustomNavResidencyTestScene::MakeRegion(
	const FCustomNavRegionKey& Key, const FVector& Origin, const FIntPoint& GridSize)
{
	FCustomNavRegionBuildRequest Request;
	Request.Region.Key = Key;
	const FVector Min(Origin.X, Origin.Y, Origin.Z + FCustomNavTileTestEnv::RegionMinZ);
	const FVector Max(Origin.X + TileSize * GridSize.X, Origin.Y + TileSize * GridSize.Y,
		Origin.Z + FCustomNavTileTestEnv::RegionMaxZ);
	Request.Region.WorldBounds = FBox(Min, Max);
	Request.Region.Settings = FCustomNavTileTestEnv::MakeSettings(true);
	Request.Residency = ECustomNavTileResidency::CallerDriven;
	return Request;
}

FBox FCustomNavResidencyTestScene::GetTileBounds(const FVector& Origin, const FIntPoint& Coord)
{
	const FVector Min(
		Origin.X + TileSize * Coord.X, Origin.Y + TileSize * Coord.Y, Origin.Z + FCustomNavTileTestEnv::RegionMinZ);
	const FVector Max(Min.X + TileSize, Min.Y + TileSize, Origin.Z + FCustomNavTileTestEnv::RegionMaxZ);
	return FBox(Min, Max);
}

FVector FCustomNavResidencyTestScene::GetTileCenter(const FVector& Origin, const FIntPoint& Coord)
{
	const FVector Center = GetTileBounds(Origin, Coord).GetCenter();
	return FVector(Center.X, Center.Y, Origin.Z);
}

double FCustomNavResidencyTestScene::GetSeamX(const FVector& Origin, const FIntPoint& Coord)
{
	return Origin.X + TileSize * (Coord.X + 1);
}

FCustomNavTileGeometry FCustomNavResidencyTestScene::MakeFloor(const FVector& Origin, const FIntPoint& Coord)
{
	FBox Floor = GetTileBounds(Origin, Coord);
	Floor.Min.Z = Origin.Z;
	Floor.Max.Z = Origin.Z;
	FCustomNavTileGeometry Tile;
	Tile.Coord = Coord;
	Tile.Geometry.Add(FCustomNavRuntimeTestScene::MakePlane(Floor));
	return Tile;
}

FCustomNavTileGeometry FCustomNavResidencyTestScene::MakeEmpty(const FIntPoint& Coord)
{
	FCustomNavTileGeometry Tile;
	Tile.Coord = Coord;
	return Tile;
}

FCustomNavTileResidencyRequest FCustomNavResidencyTestScene::MakeRequest(const FCustomNavRegionKey& Key)
{
	FCustomNavTileResidencyRequest Request;
	Request.Key = Key;
	return Request;
}

FCustomNavTileResidencyRequest FCustomNavResidencyTestScene::MakeLoad(
	const FCustomNavRegionKey& Key, const FVector& Origin, const FCoords& Floors, const FCoords& Loads)
{
	FCustomNavTileResidencyRequest Request = MakeRequest(Key);
	Request.SetGeometry.Reserve(Floors.Num());
	for (const FIntPoint& Coord : Floors)
	{
		Request.SetGeometry.Add(MakeFloor(Origin, Coord));
	}
	Request.LoadTiles = Loads;
	return Request;
}

FCustomNavTileResidencyRequest FCustomNavResidencyTestScene::MakeUnload(
	const FCustomNavRegionKey& Key, const FCoords& Tiles)
{
	FCustomNavTileResidencyRequest Request = MakeRequest(Key);
	Request.UnloadTiles = Tiles;
	return Request;
}

FCustomNavPathSubmission FCustomNavResidencyTestScene::MakePath(
	const FCustomNavRegionKey& Key, const FVector& Start, const FVector& Goal)
{
	FCustomNavPathSubmission Submission;
	Submission.Request = FCustomNavPathTestEnv::MakePathRequest(Key, Start, Goal);
	return Submission;
}

FCustomNavBuildCompletion FCustomNavResidencyTestScene::Apply(const FCustomNavRuntimeTestEnv& Env, const FString& What,
	const FCustomNavTileResidencyRequest& Request, const ECustomNavBuildStatus Expected)
{
	const FCustomNavRequestHandle Handle = Env.TestAccepted(What, Env.GetRuntime().SubmitTileResidency(Request));
	const FCustomNavBuildCompletion Completion = Env.WaitForBuild(What, Handle);
	Env.TestBuild(What, Completion, Expected, true);
	return Completion;
}

void FCustomNavResidencyTestScene::TestTiles(
	FAutomationTestBase& Test, const FString& What, const FCustomNavRegionMeshPtr& Mesh, const FCoords& Expected)
{
	if (!Test.TestTrue(FString::Printf(TEXT("%s: has a mesh"), *What), Mesh.IsValid()))
	{
		return;
	}
	FCoords Actual;
	Actual.Reserve(Mesh->Tiles.Num());
	for (const FCustomNavTileInfo& Tile : Mesh->Tiles)
	{
		Actual.Add(Tile.Coord);
	}
	Test.TestTrue(FString::Printf(TEXT("%s: resident tiles"), *What), Actual == Expected);
	Test.TestTrue(FString::Printf(TEXT("%s: knows its grid"), *What), Mesh->TileGridSize.X * Mesh->TileGridSize.Y > 0);
}

void FCustomNavResidencyTestScene::TestSameMesh(FAutomationTestBase& Test, const FString& What,
	const FCustomNavRegionMeshPtr& Actual, const FCustomNavRegionMeshPtr& Expected)
{
	if (!Test.TestTrue(FString::Printf(TEXT("%s: both meshes exist"), *What), Actual.IsValid() && Expected.IsValid()))
	{
		return;
	}
	Test.TestTrue(FString::Printf(TEXT("%s: same vertices"), *What), Actual->PolyVertices == Expected->PolyVertices);
	Test.TestTrue(FString::Printf(TEXT("%s: same polygons"), *What),
		Actual->PolyIndices == Expected->PolyIndices && Actual->PolyOffsets == Expected->PolyOffsets);
	Test.TestTrue(FString::Printf(TEXT("%s: same detail mesh"), *What),
		Actual->DetailVertices == Expected->DetailVertices && Actual->DetailTriangles == Expected->DetailTriangles);
}

bool FCustomNavResidencyTestScene::WaitForRetainedMeshes(const FCustomNavRuntime& Runtime)
{
	const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
	while (Runtime.GetStats().RetainedMeshBytes > 0)
	{
		if (FPlatformTime::Seconds() > Deadline)
		{
			return false;
		}
		FPlatformProcess::Sleep(PollSeconds);
	}
	return true;
}

#endif
