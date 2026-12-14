// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationChunkBoundsEntry.h"

/**
 * Bounds of the chunks of a region's latest geometry. An update passes all geometry of its region and shares what did not
 * change, so the bounds of large chunks are remembered instead of reading every vertex again.
 */
class FCustomNavChunkBoundsCache
{
public:
	/** Takes over new geometry. Remembers nothing about chunks that are not part of it. */
	void Update(const TArray<FCustomNavGeometryChunkPtr>& Chunks);
	/** Bounds of every chunk of the latest geometry, in order. */
	[[nodiscard]] const TArray<FBox>& GetBounds() const { return Bounds; }

private:
	using FEntryMap = TMap<const FCustomNavGeometryChunk*, FCustomNavChunkBoundsEntry>;

	/** Reading fewer vertices than this is not slower than looking the chunk up. */
	static constexpr int32 MinRememberedVertices = 64;

	/** Bounds of a large chunk: those in OldEntries, or read from its vertices. */
	[[nodiscard]] static FBox FindOrCompute(const FCustomNavGeometryChunkPtr& Chunk, const FEntryMap& OldEntries);

	TArray<FBox> Bounds;
	FEntryMap Entries;
};
