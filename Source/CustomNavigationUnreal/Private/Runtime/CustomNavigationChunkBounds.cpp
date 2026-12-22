// Created by Stalker7274

#include "Runtime/CustomNavigationChunkBounds.h"
#include "Data/Struct/CustomNavigationCancellation.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"

bool FCustomNavChunkBounds::Compute(
	const FCustomNavGeometryChunk& Chunk, const FCustomNavCancellation& Cancellation, FBox& OutBounds)
{
	OutBounds = FBox(ForceInit);
	if (Chunk.Vertices.IsEmpty() && !Chunk.Indices.IsEmpty())
	{
		OutBounds = MakeUnbounded();
		return true;
	}
	for (const FVector& Vertex : Chunk.Vertices)
	{
		if (Cancellation.IsCancelled())
		{
			return false;
		}
		if (Vertex.ContainsNaN())
		{
			OutBounds = MakeUnbounded();
			return true;
		}
		OutBounds += Vertex;
	}
	for (const FCustomNavSolidVolume& Volume : Chunk.SolidVolumes)
	{
		if (!TryAccumulateVolume(Volume, Cancellation, OutBounds))
		{
			OutBounds = MakeUnbounded();
			break;
		}
	}
	return !Cancellation.IsCancelled();
}

bool FCustomNavChunkBounds::IsUnbounded(const FBox& Bounds)
{
	return Bounds.IsValid != 0 && Bounds.Equals(MakeUnbounded());
}

FBox FCustomNavChunkBounds::MakeUnbounded()
{
	return FBox(FVector(-UE_DOUBLE_BIG_NUMBER), FVector(UE_DOUBLE_BIG_NUMBER));
}

bool FCustomNavChunkBounds::TryAccumulateVolume(
	const FCustomNavSolidVolume& Volume, const FCustomNavCancellation& Cancellation, FBox& OutBounds)
{
	if (Volume.Footprint.IsEmpty() || !FMath::IsFinite(Volume.MinZ) || !FMath::IsFinite(Volume.MaxZ))
	{
		return false;
	}
	for (const FVector2D& Point : Volume.Footprint)
	{
		if (Cancellation.IsCancelled() || Point.ContainsNaN())
		{
			return false;
		}
		OutBounds += FVector(Point, Volume.MinZ);
		OutBounds += FVector(Point, Volume.MaxZ);
	}
	return true;
}
