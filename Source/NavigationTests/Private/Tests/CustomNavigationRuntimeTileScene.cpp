// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTileScene.h"
#include "Tests/CustomNavigationTileTestEnv.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavRegionBuildRequest FCustomNavRuntimeTileScene::MakeStreamingRegion(
	const FCustomNavRegionKey& Key, const FVector& Center)
{
	FCustomNavRegionBuildRequest Request = FCustomNavRuntimeTestScene::MakeRegion(Key, Center, FGeometry());
	Request.Mode = ECustomNavRegionMode::Streaming;
	return Request;
}

FCustomNavTileKey FCustomNavRuntimeTileScene::MakeKey(const FCustomNavRegionKey& Region, const FIntPoint& Coord)
{
	FCustomNavTileKey Key;
	Key.Region = Region;
	Key.Coord = Coord;
	return Key;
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
