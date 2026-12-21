// Created by Stalker7274

#include "Tests/CustomNavigationResidencyStreamingScene.h"
#include "Data/Struct/CustomNavigationRegionMesh.h"
#include "Data/Struct/CustomNavigationRuntimeStats.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

const FIntPoint FCustomNavResidencyStreamingScene::GridSize(GridColumns, GridRows);
// Matches FCustomNavTileAssembler::StageName, which is private to the runtime module.
const FName FCustomNavResidencyStreamingScene::AssemblyStage(TEXT("TileAssembly"));

FCustomNavResidencyStreamingScene::FCoords FCustomNavResidencyStreamingScene::GetColumns(
	const int32 First, const int32 Last)
{
	const int32 FirstX = FMath::Max(0, First);
	const int32 LastX = FMath::Min(GridSize.X - 1, Last);
	FCoords Coords;
	Coords.Reserve(FMath::Max(0, LastX - FirstX + 1) * GridSize.Y);
	for (int32 Y = 0; Y < GridSize.Y; ++Y)
	{
		for (int32 X = FirstX; X <= LastX; ++X)
		{
			Coords.Add(FIntPoint(X, Y));
		}
	}
	return Coords;
}

FCustomNavTileResidencyRequest FCustomNavResidencyStreamingScene::MakeWindow(
	const FCustomNavRegionKey& Key, const FVector& Origin, const int32 First)
{
	const int32 Last = First + WindowColumns - 1;
	FCustomNavTileResidencyRequest Request = FCustomNavResidencyTestScene::MakeRequest(Key);
	AddFloors(Origin, GetColumns(First - 1, Last + 1), Request);
	Request.LoadTiles = GetColumns(First, Last);
	return Request;
}

FCustomNavTileResidencyRequest FCustomNavResidencyStreamingScene::MakeStep(
	const FCustomNavRegionKey& Key, const FVector& Origin, const int32 First)
{
	const int32 Last = First + WindowColumns - 1;
	FCustomNavTileResidencyRequest Request = FCustomNavResidencyTestScene::MakeRequest(Key);
	AddFloors(Origin, GetColumns(Last + 1, Last + 1), Request);
	Request.RemoveGeometry = GetColumns(First - 2, First - 2);
	Request.LoadTiles = GetColumns(Last, Last);
	Request.UnloadTiles = GetColumns(First - 1, First - 1);
	return Request;
}

void FCustomNavResidencyStreamingScene::LogStep(FAutomationTestBase& Test, const FString& What,
	const FCustomNavRegionMesh& Mesh, const FCustomNavRuntimeStats& Stats, const double LatencyMs)
{
	double BakeMs = 0.0;
	double CollectMs = 0.0;
	for (const FCustomNavTileInfo& Tile : Mesh.Tiles)
	{
		if (Tile.bRebuilt)
		{
			BakeMs += Tile.BakeMs;
			CollectMs += Tile.CollectMs;
		}
	}
	Test.AddInfo(FString::Printf(TEXT("%s: %d of %d tiles baked in %.2f ms (collection %.2f ms), assembly %.2f ms, "
									  "published after %.2f ms; retained meshes %.1f KiB, tile cache %.1f KiB, "
									  "geometry %.1f KiB"),
		*What, Mesh.NumRebuiltTiles(), Mesh.Tiles.Num(), BakeMs, CollectMs, Mesh.StageTimingsMs.FindRef(AssemblyStage),
		LatencyMs, Stats.RetainedMeshBytes / BytesPerKiB, Stats.TileCacheBytes / BytesPerKiB,
		Stats.GeometryBytes / BytesPerKiB));
}

void FCustomNavResidencyStreamingScene::AddFloors(
	const FVector& Origin, const FCoords& Coords, FCustomNavTileResidencyRequest& Request)
{
	Request.SetGeometry.Reserve(Request.SetGeometry.Num() + Coords.Num());
	for (const FIntPoint& Coord : Coords)
	{
		Request.SetGeometry.Add(FCustomNavResidencyTestScene::MakeFloor(Origin, Coord));
	}
}

#endif
