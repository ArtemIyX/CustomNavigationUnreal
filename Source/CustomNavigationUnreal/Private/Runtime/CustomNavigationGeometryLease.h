// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"
#include "Runtime/CustomNavigationMemoryBudget.h"

struct FCustomNavChunkSourceIndex;

/** Geometry of one submission together with its share of the geometry budget, given back when the lease is destroyed. */
class FCustomNavGeometryLease
{
public:
	using FByteCount = FCustomNavMemoryBudget::FByteCount;

	[[nodiscard]] static FByteCount ComputeBytes(const TArray<FCustomNavGeometryChunkPtr>& Chunks);
	/** Returns nullptr when the geometry does not fit into what is left of the budget. */
	[[nodiscard]] static TSharedPtr<const FCustomNavGeometryLease, ESPMode::ThreadSafe> TryMake(
		const TArray<FCustomNavGeometryChunkPtr>& Chunks, FByteCount Bytes, const FCustomNavMemoryBudgetRef& Budget);

	~FCustomNavGeometryLease();

	FCustomNavGeometryLease(const FCustomNavGeometryLease&) = delete;
	FCustomNavGeometryLease& operator=(const FCustomNavGeometryLease&) = delete;

	[[nodiscard]] const TArray<FCustomNavGeometryChunkPtr>& GetChunks() const { return Chunks; }

	/** Only the single build worker accesses the index. The geometry lease owns its lifetime. */
	[[nodiscard]] FCustomNavChunkSourceIndex& GetSourceIndex() const;

private:
	/** Takes over Bytes already reserved in InBudget. */
	FCustomNavGeometryLease(const TArray<FCustomNavGeometryChunkPtr>& InChunks, FByteCount InBytes,
		const FCustomNavMemoryBudgetRef& InBudget);

	TArray<FCustomNavGeometryChunkPtr> Chunks;
	mutable TUniquePtr<FCustomNavChunkSourceIndex> SourceIndex;
	FByteCount Bytes;
	FCustomNavMemoryBudgetRef Budget;
};

using FCustomNavGeometryLeasePtr = TSharedPtr<const FCustomNavGeometryLease, ESPMode::ThreadSafe>;
