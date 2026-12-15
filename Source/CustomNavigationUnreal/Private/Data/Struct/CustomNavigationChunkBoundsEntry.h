// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"

/** Remembered bounds of one geometry chunk. */
struct FCustomNavChunkBoundsEntry
{
	/**
	 * Says whether the chunk is still the one the bounds were read from: while it lives no other chunk can have its
	 * address. Weak, because geometry is only held for unfinished builds.
	 */
	TWeakPtr<const FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk;
	FBox Bounds = FBox(ForceInit);
};
