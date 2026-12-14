// Created by Stalker7274

#include "Runtime/CustomNavigationChunkBoundsCache.h"
#include "Runtime/CustomNavigationChunkBounds.h"

void FCustomNavChunkBoundsCache::Update(const TArray<FCustomNavGeometryChunkPtr>& Chunks)
{
	FEntryMap NewEntries;
	NewEntries.Reserve(Entries.Num());
	Bounds.Reset(Chunks.Num());
	for (const FCustomNavGeometryChunkPtr& Chunk : Chunks)
	{
		if (Chunk->Vertices.Num() < MinRememberedVertices)
		{
			Bounds.Add(FCustomNavChunkBounds::Compute(*Chunk));
			continue;
		}
		FCustomNavChunkBoundsEntry Entry;
		Entry.Chunk = Chunk;
		Entry.Bounds = FindOrCompute(Chunk, Entries);
		Bounds.Add(Entry.Bounds);
		NewEntries.Add(Chunk.Get(), MoveTemp(Entry));
	}
	Entries = MoveTemp(NewEntries);
}

FBox FCustomNavChunkBoundsCache::FindOrCompute(const FCustomNavGeometryChunkPtr& Chunk, const FEntryMap& OldEntries)
{
	const FCustomNavChunkBoundsEntry* const Entry = OldEntries.Find(Chunk.Get());
	if (Entry != nullptr && Entry->Chunk.IsValid())
	{
		return Entry->Bounds;
	}
	return FCustomNavChunkBounds::Compute(*Chunk);
}
