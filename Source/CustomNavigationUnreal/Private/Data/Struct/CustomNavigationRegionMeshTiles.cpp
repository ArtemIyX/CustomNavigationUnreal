// Created by Stalker7274

#include "Data/Struct/CustomNavigationRegionMesh.h"

const FCustomNavTileInfo* FCustomNavRegionMesh::FindTile(const FIntPoint& Coord) const
{
	if (Coord.X < 0 || Coord.Y < 0 || Coord.X >= TileGridSize.X || Coord.Y >= TileGridSize.Y)
	{
		return nullptr;
	}
	// Tiles are in grid order, so the wanted one is found by its row-major index.
	const int32 Wanted = Coord.Y * TileGridSize.X + Coord.X;
	int32 First = 0;
	int32 Last = Tiles.Num();
	while (First < Last)
	{
		const int32 Middle = First + (Last - First) / 2;
		const FIntPoint& MiddleCoord = Tiles[Middle].Coord;
		if (MiddleCoord.Y * TileGridSize.X + MiddleCoord.X < Wanted)
		{
			First = Middle + 1;
		}
		else
		{
			Last = Middle;
		}
	}
	return First < Tiles.Num() && Tiles[First].Coord == Coord ? &Tiles[First] : nullptr;
}

bool FCustomNavRegionMesh::ReachesUnloadedTile(const FBox& Box) const
{
	const int32 NumGridTiles = TileGridSize.X * TileGridSize.Y;
	if (NumGridTiles <= 0 || Tiles.Num() >= NumGridTiles || TileSize <= 0.0 || !Box.IsValid)
	{
		return false;
	}
	// Clamping to the region first keeps far points from overflowing the tile index.
	const FVector Min = Box.Min.ComponentMax(WorldBounds.Min);
	const FVector Max = Box.Max.ComponentMin(WorldBounds.Max);
	if (Min.X > Max.X || Min.Y > Max.Y)
	{
		return false;
	}
	const int32 FirstX = FMath::FloorToInt32((Min.X - WorldBounds.Min.X) / TileSize);
	const int32 FirstY = FMath::FloorToInt32((Min.Y - WorldBounds.Min.Y) / TileSize);
	const int32 LastX = FMath::Min(TileGridSize.X - 1, FMath::FloorToInt32((Max.X - WorldBounds.Min.X) / TileSize));
	const int32 LastY = FMath::Min(TileGridSize.Y - 1, FMath::FloorToInt32((Max.Y - WorldBounds.Min.Y) / TileSize));
	for (int32 TileY = FirstY; TileY <= LastY; ++TileY)
	{
		for (int32 TileX = FirstX; TileX <= LastX; ++TileX)
		{
			if (FindTile(FIntPoint(TileX, TileY)) == nullptr)
			{
				return true;
			}
		}
	}
	return false;
}
