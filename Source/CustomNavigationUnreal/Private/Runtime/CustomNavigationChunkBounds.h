// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

struct FCustomNavCancellation;
struct FCustomNavGeometryChunk;
struct FCustomNavSolidVolume;

/** Bounds used to pick the chunks a tile needs. */
class FCustomNavChunkBounds
{
public:
	/**
	 * Bounds of the chunk's vertices and solid volumes, invalid for an empty chunk. A broken chunk whose extent cannot
	 * be told reaches every tile. Returns false if cancelled.
	 */
	[[nodiscard]] static bool Compute(
		const FCustomNavGeometryChunk& Chunk, const FCustomNavCancellation& Cancellation, FBox& OutBounds);
	/** The bounds are those of a broken chunk whose extent cannot be told. */
	[[nodiscard]] static bool IsUnbounded(const FBox& Bounds);

private:
	[[nodiscard]] static FBox MakeUnbounded();
	[[nodiscard]] static bool TryAccumulateVolume(
		const FCustomNavSolidVolume& Volume, const FCustomNavCancellation& Cancellation, FBox& OutBounds);
};
