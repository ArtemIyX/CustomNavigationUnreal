// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Templates/UniquePtr.h"

#if WITH_DEV_AUTOMATION_TESTS

std::atomic<uint64> FCustomNavRuntimeTestScene::LastObjectId{0};

FCustomNavRuntimeTestScene::FGeometry FCustomNavRuntimeTestScene::MakeFloor(const FVector& Center)
{
	FGeometry Floor;
	Floor.Reserve(FCustomNavTileTestEnv::NumTiles);
	for (int32 Index = 0; Index < FCustomNavTileTestEnv::NumTiles; ++Index)
	{
		const FIntPoint Coord(Index % FCustomNavTileTestEnv::TilesPerAxis, Index / FCustomNavTileTestEnv::TilesPerAxis);
		FBox Tile = FCustomNavTileTestEnv::GetTileBounds(Center, Coord);
		Tile.Max.Z = Center.Z;
		const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk = MakeChunk();
		AddTop(*Chunk, Tile);
		Floor.Add(Chunk);
	}
	return Floor;
}

FBox FCustomNavRuntimeTestScene::MakeObstacleBounds(const FVector& Center)
{
	const FVector HalfSize(ObstacleHalfSize, ObstacleHalfSize, 0.0);
	return FBox(Center - HalfSize, Center + HalfSize + FVector(0.0, 0.0, FCustomNavTileTestEnv::ObstacleHeight));
}

FBox FCustomNavRuntimeTestScene::MakeRouteObstacle(const FVector& Center)
{
	constexpr double SeamDistance = FCustomNavTileTestEnv::TileSize / 4.0;
	return MakeObstacleBounds(Center - FVector(SeamDistance, SeamDistance, 0.0));
}

FCustomNavGeometryChunkPtr FCustomNavRuntimeTestScene::MakeBox(const FBox& Box)
{
	const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk = MakeChunk();
	AddTop(*Chunk, Box);
	AddWalls(*Chunk, Box);
	return Chunk;
}

FCustomNavGeometryChunkPtr FCustomNavRuntimeTestScene::MakePlane(const FBox& Box)
{
	const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk = MakeChunk();
	AddTop(*Chunk, Box);
	return Chunk;
}

FCustomNavGeometryChunkPtr FCustomNavRuntimeTestScene::MakeLargeBox(const FBox& Box)
{
	TUniquePtr<FCustomNavGeometryChunk> Chunk = MakeUnique<FCustomNavGeometryChunk>();
	SetSource(*Chunk);
	const double SliceSize = Box.GetSize().X / NumLargeBoxSlices;
	for (int32 Index = 0; Index < NumLargeBoxSlices; ++Index)
	{
		FBox Slice = Box;
		Slice.Min.X = Box.Min.X + SliceSize * Index;
		Slice.Max.X = Slice.Min.X + SliceSize;
		AddTop(*Chunk, Slice);
		AddWalls(*Chunk, Slice);
	}
	return MakeShareable(Chunk.Release());
}

FCustomNavGeometryChunkPtr FCustomNavRuntimeTestScene::MakeBrokenBox(const FBox& Box)
{
	const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk = MakeChunk();
	AddTop(*Chunk, Box);
	Chunk->Indices.Last() = Chunk->Vertices.Num();
	return Chunk;
}

FCustomNavRegionBuildRequest FCustomNavRuntimeTestScene::MakeRegion(
	const FCustomNavRegionKey& Key, const FVector& Center, const FGeometry& Geometry)
{
	FCustomNavRegionBuildRequest Request;
	Request.Region = FCustomNavTileTestEnv::MakeRegionRequest(Key, Center, true);
	Request.Geometry = Geometry;
	return Request;
}

FCustomNavRegionBuildRequest FCustomNavRuntimeTestScene::MakeFloorRegion(
	const FCustomNavRegionKey& Key, const FVector& Center)
{
	return MakeRegion(Key, Center, MakeFloor(Center));
}

FCustomNavRegionUpdateRequest FCustomNavRuntimeTestScene::MakeUpdate(
	const FCustomNavRegionKey& Key, const FGeometry& Geometry, const FBox& DirtyBounds)
{
	FCustomNavRegionUpdateRequest Request;
	Request.Key = Key;
	Request.Geometry = Geometry;
	Request.DirtyBounds.Add(DirtyBounds);
	return Request;
}

FCustomNavPathSubmission FCustomNavRuntimeTestScene::MakeCrossTilePath(
	const FCustomNavRegionKey& Key, const FVector& Center)
{
	FCustomNavPathSubmission Submission;
	Submission.Request =
		FCustomNavPathTestEnv::MakePathRequest(Key, FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0)),
			FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 1)));
	return Submission;
}

TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> FCustomNavRuntimeTestScene::MakeChunk()
{
	const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk =
		MakeShared<FCustomNavGeometryChunk, ESPMode::ThreadSafe>();
	SetSource(*Chunk);
	return Chunk;
}

void FCustomNavRuntimeTestScene::SetSource(FCustomNavGeometryChunk& Chunk)
{
	Chunk.Key = FCustomNavSourceKey(TEXT("RuntimeTest"), ++LastObjectId);
	Chunk.Revision = 1;
}

void FCustomNavRuntimeTestScene::AddQuad(FCustomNavGeometryChunk& Chunk, const FQuad& Corners)
{
	const int32 Base = Chunk.Vertices.Num();
	Chunk.Vertices.Append(Corners);
	Chunk.Indices.Append({Base, Base + 1, Base + 2, Base, Base + 2, Base + 3});
}

void FCustomNavRuntimeTestScene::AddTop(FCustomNavGeometryChunk& Chunk, const FBox& Box)
{
	const FVector& Min = Box.Min;
	const FVector& Max = Box.Max;
	AddQuad(Chunk, {FVector(Min.X, Min.Y, Max.Z), FVector(Max.X, Min.Y, Max.Z), FVector(Max.X, Max.Y, Max.Z),
					   FVector(Min.X, Max.Y, Max.Z)});
}

void FCustomNavRuntimeTestScene::AddWalls(FCustomNavGeometryChunk& Chunk, const FBox& Box)
{
	const FVector& Min = Box.Min;
	const FVector& Max = Box.Max;
	AddQuad(Chunk, {Min, FVector(Max.X, Min.Y, Min.Z), FVector(Max.X, Min.Y, Max.Z), FVector(Min.X, Min.Y, Max.Z)});
	AddQuad(Chunk, {FVector(Max.X, Min.Y, Min.Z), FVector(Max.X, Max.Y, Min.Z), Max, FVector(Max.X, Min.Y, Max.Z)});
	AddQuad(Chunk, {FVector(Max.X, Max.Y, Min.Z), FVector(Min.X, Max.Y, Min.Z), FVector(Min.X, Max.Y, Max.Z), Max});
	AddQuad(Chunk, {FVector(Min.X, Max.Y, Min.Z), Min, FVector(Min.X, Min.Y, Max.Z), FVector(Min.X, Max.Y, Max.Z)});
}

#endif
