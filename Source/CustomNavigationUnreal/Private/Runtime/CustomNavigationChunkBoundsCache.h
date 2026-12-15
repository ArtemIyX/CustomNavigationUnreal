// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationChunkBoundsEntry.h"

class FCustomNavTileGrid;
struct FCustomNavCancellation;
struct FCustomNavChunkSourceIndex;

/** Tile source index of the latest geometry. Retains only weak references to chunks whose bounds are cached. */
class FCustomNavChunkBoundsCache
{
public:
	/** Replaces the index only when all chunks were processed. */
	[[nodiscard]] bool Update(const TArray<FCustomNavGeometryChunkPtr>& Chunks, const FCustomNavTileGrid& Grid,
		const FCustomNavCancellation& Cancellation, FCustomNavChunkSourceIndex& OutIndex);
	/** Returns sources in submission order, including conservative candidates whose exact extent is unknown. */
	[[nodiscard]] static TArray<const FCustomNavGeometryChunk*> FindSources(
		const TArray<FCustomNavGeometryChunkPtr>& Chunks, const FCustomNavTileGrid& Grid, const FIntPoint& Coord,
		const FCustomNavCancellation& Cancellation, const FCustomNavChunkSourceIndex& SourceIndex);

private:
	using FEntryMap = TMap<const FCustomNavGeometryChunk*, FCustomNavChunkBoundsEntry>;

	/** Reading fewer vertices than this is not slower than looking the chunk up. */
	static constexpr int32 MinRememberedVertices = 64;
	/** Large or malformed chunks use one bounds entry instead of making a copy of their index in every tile. */
	static constexpr int32 MaxBucketsPerChunk = 8;

	[[nodiscard]] bool FindOrCompute(
		const FCustomNavGeometryChunkPtr& Chunk, const FCustomNavCancellation& Cancellation, FBox& OutBounds) const;

	FEntryMap Entries;
};
