// Created by Stalker7274

#include "Runtime/CustomNavigationGeometryLease.h"
#include "Runtime/CustomNavigationChunkSourceIndex.h"

FCustomNavGeometryLease::FByteCount FCustomNavGeometryLease::ComputeBytes(
	const TArray<FCustomNavGeometryChunkPtr>& Chunks)
{
	FByteCount Bytes = Chunks.Num() * static_cast<FByteCount>(sizeof(FCustomNavGeometryChunkPtr));
	for (const FCustomNavGeometryChunkPtr& Chunk : Chunks)
	{
		check(Chunk.IsValid());
		Bytes += static_cast<FByteCount>(Chunk->GetRetainedSize());
	}
	return Bytes;
}

FCustomNavGeometryLeasePtr FCustomNavGeometryLease::TryMake(
	TArray<FCustomNavGeometryChunkPtr>&& Chunks, const FByteCount Bytes, const FCustomNavMemoryBudgetRef& Budget)
{
	if (!Budget->TryReserve(Bytes))
	{
		return nullptr;
	}
	return MakeShareable(new FCustomNavGeometryLease(MoveTemp(Chunks), Bytes, Budget));
}

FCustomNavGeometryLease::FCustomNavGeometryLease(
	TArray<FCustomNavGeometryChunkPtr>&& InChunks, const FByteCount InBytes, const FCustomNavMemoryBudgetRef& InBudget)
	: Chunks(MoveTemp(InChunks))
	, Bytes(InBytes)
	, Budget(InBudget)
{
}

FCustomNavChunkSourceIndex& FCustomNavGeometryLease::GetSourceIndex() const
{
	if (!SourceIndex.IsValid())
	{
		SourceIndex = MakeUnique<FCustomNavChunkSourceIndex>();
	}
	return *SourceIndex;
}

FCustomNavGeometryLease::~FCustomNavGeometryLease()
{
	// The chunks go first, so the budget never reports memory as free while this lease still holds it.
	SourceIndex.Reset();
	Chunks.Empty();
	Budget->Release(Bytes);
}
