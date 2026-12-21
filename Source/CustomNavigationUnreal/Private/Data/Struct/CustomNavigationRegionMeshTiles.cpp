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
	if (Box.Min.ContainsNaN() || Box.Max.ContainsNaN() || WorldBounds.Min.ContainsNaN() || WorldBounds.Max.ContainsNaN()
		|| !FMath::IsFinite(TileSize))
	{
		return false;
	}
	const FVector GridMax(WorldBounds.Min.X + (TileGridSize.X - 1) * TileSize + TileSize,
		WorldBounds.Min.Y + (TileGridSize.Y - 1) * TileSize + TileSize, WorldBounds.Max.Z);
	if (!FBox(WorldBounds.Min, GridMax).Intersect(Box))
	{
		return false;
	}
	const FVector Min = Box.Min.ComponentMax(WorldBounds.Min);
	const FVector Max = Box.Max.ComponentMin(GridMax);
	// Include adjacent candidates at exact seams, then test their actual closed core bounds.
	const int32 FirstX = FMath::Max(0, FMath::FloorToInt32((Min.X - WorldBounds.Min.X) / TileSize) - 1);
	const int32 FirstY = FMath::Max(0, FMath::FloorToInt32((Min.Y - WorldBounds.Min.Y) / TileSize) - 1);
	const int32 LastX = FMath::Min(TileGridSize.X - 1, FMath::FloorToInt32((Max.X - WorldBounds.Min.X) / TileSize) + 1);
	const int32 LastY = FMath::Min(TileGridSize.Y - 1, FMath::FloorToInt32((Max.Y - WorldBounds.Min.Y) / TileSize) + 1);
	for (int32 TileY = FirstY; TileY <= LastY; ++TileY)
	{
		for (int32 TileX = FirstX; TileX <= LastX; ++TileX)
		{
			const FVector TileMin(
				WorldBounds.Min.X + TileX * TileSize, WorldBounds.Min.Y + TileY * TileSize, WorldBounds.Min.Z);
			const FVector TileMax(TileMin.X + TileSize, TileMin.Y + TileSize, WorldBounds.Max.Z);
			if (FBox(TileMin, TileMax).Intersect(Box) && FindTile(FIntPoint(TileX, TileY)) == nullptr)
			{
				return true;
			}
		}
	}
	return false;
}
