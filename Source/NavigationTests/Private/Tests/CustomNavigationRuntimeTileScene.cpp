// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTileScene.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Runtime/CustomNavigationRuntime.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavRegionBuildRequest FCustomNavRuntimeTileScene::MakeStreamingRegion(
	const FCustomNavRegionKey& Key, const FVector& Center)
{
	FCustomNavRegionBuildRequest Request = FCustomNavRuntimeTestScene::MakeRegion(Key, Center, FGeometry());
	Request.Mode = ECustomNavRegionMode::Streaming;
	return Request;
}

FCustomNavTileKey FCustomNavRuntimeTileScene::MakeKey(
	const FCustomNavRuntime& Runtime, const FCustomNavRegionBuildRequest& Region, const FIntPoint& Coord)
{
	const double Width = static_cast<double>(Region.Region.Settings.CellSize) * Region.Region.Settings.TileSizeCells;
	FCustomNavTileResolveRequest Request;
	Request.Region = Region.Region.Key;
	Request.CoordinateFrame = Region.CoordinateFrame;
	Request.Point = Region.Region.WorldBounds.Min + FVector((Coord.X + 0.5) * Width, (Coord.Y + 0.5) * Width, 0.0);
	return Runtime.ResolveTile(Request).Key;
}

TArray<FIntPoint> FCustomNavRuntimeTileScene::GetCoords()
{
	TArray<FIntPoint> Coords;
	Coords.Reserve(FCustomNavTileTestEnv::NumTiles);
	for (int32 Y = 0; Y < FCustomNavTileTestEnv::TilesPerAxis; ++Y)
	{
		for (int32 X = 0; X < FCustomNavTileTestEnv::TilesPerAxis; ++X)
		{
			Coords.Emplace(X, Y);
		}
	}
	return Coords;
}

FCustomNavTileLoadRequest FCustomNavRuntimeTileScene::MakeLoad(
	const FCustomNavTileKey& Key, const uint64 InputRevision, const FGeometry& Geometry)
{
	FCustomNavTileLoadRequest Request;
	Request.Key = Key;
	Request.InputRevision = InputRevision;
	Request.Geometry = Geometry;
	return Request;
}

FCustomNavTileUpdateRequest FCustomNavRuntimeTileScene::MakeUpdate(
	const FCustomNavTileLoadRequest& Load, const uint64 Generation)
{
	FCustomNavTileUpdateRequest Request;
	Request.Key = Load.Key;
	Request.ExpectedGeneration = Generation;
	Request.InputRevision = Load.InputRevision;
	Request.Geometry = Load.Geometry;
	return Request;
}

FCustomNavTileUnloadRequest FCustomNavRuntimeTileScene::MakeUnload(
	const FCustomNavTileKey& Key, const uint64 Generation)
{
	FCustomNavTileUnloadRequest Request;
	Request.Key = Key;
	Request.ExpectedGeneration = Generation;
	return Request;
}

#endif
