// Created by Stalker7274

#include "Tests/CustomNavigationSpatialTestScene.h"
#include "Data/CustomNavigationConstants.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Tests/CustomNavigationTileTestEnv.h"

#if WITH_DEV_AUTOMATION_TESTS

std::atomic<uint64> FCustomNavSpatialTestScene::LastObjectId{0};

FCustomNavRegionBuildRequest FCustomNavSpatialTestScene::MakeStackedRegion(
	const FCustomNavRegionKey& Key, const FVector& Center)
{
	FGeometry Geometry = FCustomNavRuntimeTestScene::MakeFloor(Center);
	const FBox Deck =
		FCustomNavTileTestEnv::GetTileBounds(Center, FIntPoint(0, 0)).ExpandBy(FVector(-DeckInset, -DeckInset, 0.0));
	const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk = MakeChunk();
	AddPlane(*Chunk, Deck, Center.Z + DeckHeight, CustomNavigation::Area::Walkable);
	Geometry.Add(Chunk);
	return FCustomNavRuntimeTestScene::MakeRegion(Key, Center, Geometry);
}

FCustomNavRegionBuildRequest FCustomNavSpatialTestScene::MakeStripRegion(
	const FCustomNavRegionKey& Key, const FVector& Center)
{
	FGeometry Geometry;
	Geometry.Reserve(FCustomNavTileTestEnv::NumTiles);
	for (int32 Index = 0; Index < FCustomNavTileTestEnv::NumTiles; ++Index)
	{
		const FIntPoint Coord(Index % FCustomNavTileTestEnv::TilesPerAxis, Index / FCustomNavTileTestEnv::TilesPerAxis);
		FBox Tile = FCustomNavTileTestEnv::GetTileBounds(Center, Coord);
		Tile.Max.Z = Center.Z;
		if (Coord.X == 0)
		{
			const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk = MakeChunk();
			AddPlane(*Chunk, Tile, Center.Z, CustomNavigation::Area::Walkable);
			Geometry.Add(Chunk);
			continue;
		}
		Geometry.Add(MakeStripTile(Tile, Center.X + StripMinOffset, Center.X + StripMaxOffset));
	}
	return FCustomNavRuntimeTestScene::MakeRegion(Key, Center, Geometry);
}

FCustomNavRegionBuildRequest FCustomNavSpatialTestScene::MakeStepRegion(
	const FCustomNavRegionKey& Key, const FVector& Center)
{
	return FCustomNavRuntimeTestScene::MakeRegion(Key, Center, MakeTileFloors(Center, FIntPoint(1, 1), StepHeight));
}

FCustomNavRegionBuildRequest FCustomNavSpatialTestScene::MakeWedgeRegion(
	const FCustomNavRegionKey& Key, const FVector& Center)
{
	const FIntPoint WedgeTile(0, 0);
	FGeometry Geometry;
	Geometry.Reserve(FCustomNavTileTestEnv::NumTiles);
	for (int32 Index = 0; Index < FCustomNavTileTestEnv::NumTiles; ++Index)
	{
		const FIntPoint Coord(Index % FCustomNavTileTestEnv::TilesPerAxis, Index / FCustomNavTileTestEnv::TilesPerAxis);
		const FBox Tile = FCustomNavTileTestEnv::GetTileBounds(Center, Coord);
		if (Coord == WedgeTile)
		{
			Geometry.Add(MakeWedgeTile(Tile, Center.Z));
			continue;
		}
		const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk = MakeChunk();
		AddPlane(*Chunk, Tile, Center.Z, CustomNavigation::Area::Walkable);
		Geometry.Add(Chunk);
	}
	return FCustomNavRuntimeTestScene::MakeRegion(Key, Center, Geometry);
}

FVector FCustomNavSpatialTestScene::GetWedgeCenter(const FVector& Center)
{
	constexpr double NumCorners = 3.0;
	const FBox Tile = FCustomNavTileTestEnv::GetTileBounds(Center, FIntPoint(0, 0));
	const FVector Corners = FVector(Tile.Min.X, Tile.Min.Y, Center.Z) + FVector(Tile.Max.X, Tile.Min.Y, Center.Z)
						  + FVector(Tile.Min.X, Tile.Max.Y, Center.Z);
	return Corners / NumCorners;
}

FVector FCustomNavSpatialTestScene::GetWedgeEdgePoint(const FVector& Center, const double Fraction)
{
	const FBox Tile = FCustomNavTileTestEnv::GetTileBounds(Center, FIntPoint(0, 0));
	const FVector From(Tile.Max.X, Tile.Min.Y, Center.Z);
	const FVector To(Tile.Min.X, Tile.Max.Y, Center.Z);
	return FMath::Lerp(From, To, Fraction);
}

FCustomNavProjectionRequest FCustomNavSpatialTestScene::MakeProjection(
	const FCustomNavRegionKey& Key, const FVector& Point)
{
	FCustomNavProjectionRequest Request;
	Request.Key = Key;
	Request.Point = Point;
	return Request;
}

FCustomNavRaycastRequest FCustomNavSpatialTestScene::MakeRaycast(
	const FCustomNavRegionKey& Key, const FVector& Start, const FVector& End)
{
	FCustomNavRaycastRequest Request;
	Request.Key = Key;
	Request.Start.Location = Start;
	Request.End = End;
	return Request;
}

FCustomNavReachabilityRequest FCustomNavSpatialTestScene::MakeReachability(
	const FCustomNavRegionKey& Key, const FVector& Start, const float MaxCost)
{
	FCustomNavReachabilityRequest Request;
	Request.Key = Key;
	Request.Start.Location = Start;
	Request.MaxCost = MaxCost;
	return Request;
}

FCustomNavRaycastRequest FCustomNavSpatialTestScene::WithStartPolygon(
	const FCustomNavRaycastRequest& Request, const FCustomNavPolygonRef& Polygon)
{
	FCustomNavRaycastRequest Result = Request;
	Result.Start.Polygon = Polygon;
	return Result;
}

FCustomNavReachabilityRequest FCustomNavSpatialTestScene::WithStartPolygon(
	const FCustomNavReachabilityRequest& Request, const FCustomNavPolygonRef& Polygon)
{
	FCustomNavReachabilityRequest Result = Request;
	Result.Start.Polygon = Polygon;
	return Result;
}

bool FCustomNavSpatialTestScene::IsOverTile(const FVector& Center, const FIntPoint& Coord, const FVector& Location)
{
	const FBox Tile = FCustomNavTileTestEnv::GetTileBounds(Center, Coord);
	return Location.X >= Tile.Min.X && Location.X <= Tile.Max.X && Location.Y >= Tile.Min.Y && Location.Y <= Tile.Max.Y;
}

FCustomNavSpatialTestScene::FGeometry FCustomNavSpatialTestScene::MakeTileFloors(
	const FVector& Center, const FIntPoint& RaisedTile, const double RaisedBy)
{
	FGeometry Floor;
	Floor.Reserve(FCustomNavTileTestEnv::NumTiles);
	for (int32 Index = 0; Index < FCustomNavTileTestEnv::NumTiles; ++Index)
	{
		const FIntPoint Coord(Index % FCustomNavTileTestEnv::TilesPerAxis, Index / FCustomNavTileTestEnv::TilesPerAxis);
		const double Height = Coord == RaisedTile ? Center.Z + RaisedBy : Center.Z;
		const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk = MakeChunk();
		AddPlane(*Chunk, FCustomNavTileTestEnv::GetTileBounds(Center, Coord), Height, CustomNavigation::Area::Walkable);
		Floor.Add(Chunk);
	}
	return Floor;
}

FCustomNavGeometryChunkPtr FCustomNavSpatialTestScene::MakeStripTile(
	const FBox& Tile, const double StripMinX, const double StripMaxX)
{
	const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk = MakeChunk();
	FBox Before = Tile;
	Before.Max.X = StripMinX;
	FBox Strip = Tile;
	Strip.Min.X = StripMinX;
	Strip.Max.X = StripMaxX;
	FBox After = Tile;
	After.Min.X = StripMaxX;
	AddPlane(*Chunk, Before, Tile.Max.Z, CustomNavigation::Area::Walkable);
	AddPlane(*Chunk, Strip, Tile.Max.Z, StripArea);
	AddPlane(*Chunk, After, Tile.Max.Z, CustomNavigation::Area::Walkable);
	return Chunk;
}

FCustomNavGeometryChunkPtr FCustomNavSpatialTestScene::MakeWedgeTile(const FBox& Tile, const double Height)
{
	const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk = MakeChunk();
	Chunk->Vertices.Append({FVector(Tile.Min.X, Tile.Min.Y, Height), FVector(Tile.Max.X, Tile.Min.Y, Height),
		FVector(Tile.Min.X, Tile.Max.Y, Height)});
	Chunk->Indices.Append({0, 1, 2});
	Chunk->TriangleAreas.Add(CustomNavigation::Area::Walkable);
	return Chunk;
}

TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> FCustomNavSpatialTestScene::MakeChunk()
{
	const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk =
		MakeShared<FCustomNavGeometryChunk, ESPMode::ThreadSafe>();
	Chunk->Key = FCustomNavSourceKey(TEXT("SpatialTest"), ++LastObjectId);
	Chunk->Revision = 1;
	return Chunk;
}

void FCustomNavSpatialTestScene::AddPlane(
	FCustomNavGeometryChunk& Chunk, const FBox& Rect, const double Height, const FAreaId Area)
{
	const int32 Base = Chunk.Vertices.Num();
	const FVector& Min = Rect.Min;
	const FVector& Max = Rect.Max;
	Chunk.Vertices.Append({FVector(Min.X, Min.Y, Height), FVector(Max.X, Min.Y, Height), FVector(Max.X, Max.Y, Height),
		FVector(Min.X, Max.Y, Height)});
	Chunk.Indices.Append({Base, Base + 1, Base + 2, Base, Base + 2, Base + 3});
	Chunk.TriangleAreas.Append({Area, Area});
	check(Chunk.TriangleAreas.Num() * 3 == Chunk.Indices.Num());
}

#endif
