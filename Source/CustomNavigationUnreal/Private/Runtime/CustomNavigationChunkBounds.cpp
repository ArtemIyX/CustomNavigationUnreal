// Created by Stalker7274

#include "Runtime/CustomNavigationChunkBounds.h"

TArray<FBox> FCustomNavChunkBounds::ComputeAll(const TArray<FCustomNavGeometryChunkPtr>& Chunks)
{
	TArray<FBox> Bounds;
	Bounds.Reserve(Chunks.Num());
	for (const FCustomNavGeometryChunkPtr& Chunk : Chunks)
	{
		Bounds.Add(Compute(*Chunk));
	}
	return Bounds;
}

FBox FCustomNavChunkBounds::Compute(const FCustomNavGeometryChunk& Chunk)
{
	if (Chunk.Vertices.IsEmpty() && !Chunk.Indices.IsEmpty())
	{
		return MakeUnbounded();
	}
	FBox Bounds(ForceInit);
	for (const FVector& Vertex : Chunk.Vertices)
	{
		if (Vertex.ContainsNaN())
		{
			return MakeUnbounded();
		}
		Bounds += Vertex;
	}
	for (const FCustomNavSolidVolume& Volume : Chunk.SolidVolumes)
	{
		if (!HasKnownExtent(Volume))
		{
			return MakeUnbounded();
		}
		Bounds += ComputeVolume(Volume);
	}
	return Bounds;
}

FBox FCustomNavChunkBounds::MakeUnbounded()
{
	return FBox(FVector(-UE_DOUBLE_BIG_NUMBER), FVector(UE_DOUBLE_BIG_NUMBER));
}

FBox FCustomNavChunkBounds::ComputeVolume(const FCustomNavSolidVolume& Volume)
{
	FBox Bounds(ForceInit);
	for (const FVector2D& Point : Volume.Footprint)
	{
		Bounds += FVector(Point, Volume.MinZ);
		Bounds += FVector(Point, Volume.MaxZ);
	}
	return Bounds;
}

bool FCustomNavChunkBounds::HasKnownExtent(const FCustomNavSolidVolume& Volume)
{
	for (const FVector2D& Point : Volume.Footprint)
	{
		if (Point.ContainsNaN())
		{
			return false;
		}
	}
	return !Volume.Footprint.IsEmpty() && FMath::IsFinite(Volume.MinZ) && FMath::IsFinite(Volume.MaxZ);
}
