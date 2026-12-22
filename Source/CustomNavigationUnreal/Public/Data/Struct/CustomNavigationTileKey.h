// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationRegionKey.h"

/** Names one tile of a streaming region of FCustomNavRuntime. Every field takes part in comparison and hashing. */
struct FCustomNavTileKey
{
	FCustomNavRegionKey Region;
	/** The frame the region was submitted in. A key of another frame names no tile. */
	uint64 CoordinateFrame = 0;
	/** Tile coordinate in the region grid; (0, 0) is the tile at the region's minimum X and Y. */
	FIntPoint Coord = FIntPoint::ZeroValue;
	/** Grid identity unique across runtimes in the process, from ResolveTile or the accepted SubmitRegion's GridRevision. */
	uint64 GridRevision = 0;

	bool operator==(const FCustomNavTileKey& Other) const
	{
		return Region == Other.Region && CoordinateFrame == Other.CoordinateFrame && Coord == Other.Coord
			&& GridRevision == Other.GridRevision;
	}
	bool operator!=(const FCustomNavTileKey& Other) const { return !(*this == Other); }
	friend uint32 GetTypeHash(const FCustomNavTileKey& Key)
	{
		return HashCombine(HashCombine(GetTypeHash(Key.Region), GetTypeHash(Key.CoordinateFrame)),
			HashCombine(GetTypeHash(Key.Coord), GetTypeHash(Key.GridRevision)));
	}
	FString ToString() const
	{
		return FString::Printf(
			TEXT("%s@%llu/%llu(%d, %d)"), *Region.ToString(), CoordinateFrame, GridRevision, Coord.X, Coord.Y);
	}
};
