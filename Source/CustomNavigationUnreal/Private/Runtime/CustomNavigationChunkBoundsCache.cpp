// Created by Stalker7274

#include "Runtime/CustomNavigationChunkBoundsCache.h"
#include "Build/CustomNavigationTileGrid.h"
#include "Data/Struct/CustomNavigationCancellation.h"
#include "Runtime/CustomNavigationChunkBounds.h"
#include "Runtime/CustomNavigationChunkSourceIndex.h"

bool FCustomNavChunkBoundsCache::Update(const TArray<FCustomNavGeometryChunkPtr>& Chunks,
	const FCustomNavTileGrid& Grid, const FCustomNavCancellation& Cancellation, FCustomNavChunkSourceIndex& OutIndex)
{
	FCustomNavChunkSourceIndex NewIndex;
	NewIndex.Buckets.SetNum(Grid.NumTiles());
	FEntryMap NewEntries;
	NewEntries.Reserve(FMath::Min(Entries.Num(), Chunks.Num()));
	TArray<FIntPoint> Overlaps;
	for (int32 Index = 0; Index < Chunks.Num(); ++Index)
	{
		const FCustomNavGeometryChunkPtr& Chunk = Chunks[Index];
		FBox Bounds(ForceInit);
		if (Cancellation.IsCancelled() || !FindOrCompute(Chunk, Cancellation, Bounds))
		{
			return false;
		}
		if (Chunk->Vertices.Num() >= MinRememberedVertices)
		{
			FCustomNavChunkBoundsEntry Entry;
			Entry.Chunk = Chunk;
			Entry.Bounds = Bounds;
			NewEntries.Add(Chunk.Get(), MoveTemp(Entry));
		}
		const int32 NumOverlaps = Grid.FindTilesWithClippedGeometry(Bounds, MaxBucketsPerChunk, Overlaps);
		if (NumOverlaps > MaxBucketsPerChunk)
		{
			NewIndex.WideChunks.Emplace(Index, Bounds);
			continue;
		}
		for (const FIntPoint& Coord : Overlaps)
		{
			NewIndex.Buckets[Grid.GetTileIndex(Coord)].Add(Index);
		}
	}
	if (Cancellation.IsCancelled())
	{
		return false;
	}
	OutIndex = MoveTemp(NewIndex);
	Entries = MoveTemp(NewEntries);
	return true;
}

TArray<const FCustomNavGeometryChunk*> FCustomNavChunkBoundsCache::FindSources(
	const TArray<FCustomNavGeometryChunkPtr>& Chunks, const FCustomNavTileGrid& Grid, const FIntPoint& Coord,
	const FCustomNavCancellation& Cancellation, const FCustomNavChunkSourceIndex& SourceIndex)
{
	const TArray<int32>& Bucket = SourceIndex.Buckets[Grid.GetTileIndex(Coord)];
	const FBox ClipBounds = Grid.GetClipBounds(Coord);
	TArray<const FCustomNavGeometryChunk*> Sources;
	Sources.Reserve(Bucket.Num());
	int32 NextLocal = 0;
	for (const FCustomNavChunkSourceIndex::FWideChunk& Wide : SourceIndex.WideChunks)
	{
		if (Cancellation.IsCancelled())
		{
			return Sources;
		}
		while (NextLocal < Bucket.Num() && Bucket[NextLocal] < Wide.Key)
		{
			if (Cancellation.IsCancelled())
			{
				return Sources;
			}
			Sources.Add(Chunks[Bucket[NextLocal]].Get());
			++NextLocal;
		}
		if (Wide.Value.Intersect(ClipBounds))
		{
			Sources.Add(Chunks[Wide.Key].Get());
		}
	}
	for (; NextLocal < Bucket.Num(); ++NextLocal)
	{
		if (Cancellation.IsCancelled())
		{
			break;
		}
		Sources.Add(Chunks[Bucket[NextLocal]].Get());
	}
	return Sources;
}

bool FCustomNavChunkBoundsCache::FindOrCompute(
	const FCustomNavGeometryChunkPtr& Chunk, const FCustomNavCancellation& Cancellation, FBox& OutBounds) const
{
	check(Chunk.IsValid());
	if (Chunk->Vertices.Num() >= MinRememberedVertices)
	{
		const FCustomNavChunkBoundsEntry* const Entry = Entries.Find(Chunk.Get());
		if (Entry != nullptr && Entry->Chunk.IsValid())
		{
			OutBounds = Entry->Bounds;
			return true;
		}
	}
	return FCustomNavChunkBounds::Compute(*Chunk, Cancellation, OutBounds);
}
