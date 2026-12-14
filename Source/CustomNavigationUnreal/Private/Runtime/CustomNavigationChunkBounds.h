// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"

struct FCustomNavSolidVolume;

/** Bounds used to pick the chunks a tile needs. */
class FCustomNavChunkBounds
{
public:
	/** Bounds of every chunk, in order. */
	[[nodiscard]] static TArray<FBox> ComputeAll(const TArray<FCustomNavGeometryChunkPtr>& Chunks);
	/**
	 * Bounds of the chunk's vertices and solid volumes, invalid for an empty chunk. A broken chunk whose extent cannot be
	 * told reaches everywhere: every tile picks it, and the snapshot validation then reports it.
	 */
	[[nodiscard]] static FBox Compute(const FCustomNavGeometryChunk& Chunk);

private:
	[[nodiscard]] static FBox MakeUnbounded();
	[[nodiscard]] static FBox ComputeVolume(const FCustomNavSolidVolume& Volume);
	[[nodiscard]] static bool HasKnownExtent(const FCustomNavSolidVolume& Volume);
};
