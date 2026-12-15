#pragma once

#include "CoreMinimal.h"

/** Tile lookup data for exactly one immutable geometry lease. */
struct FCustomNavChunkSourceIndex
{
	using FWideChunk = TPair<int32, FBox>;

	TArray<TArray<int32>> Buckets;
	TArray<FWideChunk> WideChunks;
};
