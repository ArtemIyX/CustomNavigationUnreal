// Created by Stalker7274

#include "Navigation/CustomNavigationChunkCropper.h"
#include "Navigation/CustomNavigationCropSource.h"
#include "Navigation/CustomNavigationCroppedChunk.h"
#include "Navigation/CustomNavigationSolidVolume.h"
#include "Navigation/CustomNavigationStaticMeshGeometry.h"
#include "Navigation/CustomNavigationVertexRemap.h"
#include "Navigation/Internal/CustomNavigationTriangleBlocks.h"

bool FCustomNavChunkCropper::IsWellFormed(const FCustomNavStaticMeshGeometry& Geometry, TConstArrayView<uint8> Areas)
{
	constexpr int32 TrianglePoints = FCustomNavTriangleBlocks::TrianglePoints;
	const int32 NumIndices = Geometry.Indices.Num();
	if (NumIndices % TrianglePoints != 0 || (!Areas.IsEmpty() && Areas.Num() != NumIndices / TrianglePoints))
	{
		return false;
	}
	for (const int32 Index : Geometry.Indices)
	{
		if (!Geometry.Vertices.IsValidIndex(Index))
		{
			return false;
		}
	}
	return true;
}

void FCustomNavChunkCropper::Crop(const FCustomNavCropSource& Source, const FBox& KeepBounds,
	FCustomNavVertexRemap& VertexRemap, FCustomNavCroppedChunk& Out)
{
	Out.Geometry = FCustomNavStaticMeshGeometry();
	Out.Areas.Reset();
	CropTriangles(Source, KeepBounds, VertexRemap, Out);
	Out.Geometry.Vertices.Reserve(VertexRemap.GetKeptVertices().Num());
	for (const int32 Vertex : VertexRemap.GetKeptVertices())
	{
		Out.Geometry.Vertices.Add(Source.Geometry.Vertices[Vertex]);
	}
	for (const FCustomNavSolidVolume& Volume : Source.Geometry.SolidVolumes)
	{
		if (ComputeVolumeBounds(Volume).Intersect(KeepBounds))
		{
			Out.Geometry.SolidVolumes.Add(Volume);
		}
	}
}

void FCustomNavChunkCropper::CropTriangles(const FCustomNavCropSource& Source, const FBox& KeepBounds,
	FCustomNavVertexRemap& VertexRemap, FCustomNavCroppedChunk& Out)
{
	const FCustomNavTriangleBlocks& Blocks = Source.Blocks;
	VertexRemap.Start(Source.Geometry.Vertices.Num());
	for (int32 Block = 0; Block < Blocks.Num(); ++Block)
	{
		if (!Blocks.MayTouch(Block, KeepBounds))
		{
			continue;
		}
		const int32 EndTriangle = Blocks.GetEndTriangle(Block);
		for (int32 Triangle = Blocks.GetFirstTriangle(Block); Triangle < EndTriangle; ++Triangle)
		{
			if (ComputeTriangleBounds(Source.Geometry, Triangle).Intersect(KeepBounds))
			{
				KeepTriangle(Source, Triangle, VertexRemap, Out);
			}
		}
	}
}

FBox FCustomNavChunkCropper::ComputeTriangleBounds(const FCustomNavStaticMeshGeometry& Geometry, const int32 Triangle)
{
	const int32 First = Triangle * FCustomNavTriangleBlocks::TrianglePoints;
	const FVector& Corner = Geometry.Vertices[Geometry.Indices[First]];
	FBox Bounds(Corner, Corner);
	Bounds += Geometry.Vertices[Geometry.Indices[First + 1]];
	Bounds += Geometry.Vertices[Geometry.Indices[First + 2]];
	return Bounds;
}

void FCustomNavChunkCropper::KeepTriangle(const FCustomNavCropSource& Source, const int32 Triangle,
	FCustomNavVertexRemap& VertexRemap, FCustomNavCroppedChunk& Out)
{
	const TArray<int32>& Indices = Source.Geometry.Indices;
	const int32 First = Triangle * FCustomNavTriangleBlocks::TrianglePoints;
	Out.Geometry.Indices.Add(VertexRemap.FindOrAdd(Indices[First]));
	Out.Geometry.Indices.Add(VertexRemap.FindOrAdd(Indices[First + 1]));
	Out.Geometry.Indices.Add(VertexRemap.FindOrAdd(Indices[First + 2]));
	if (!Source.Areas.IsEmpty())
	{
		Out.Areas.Add(Source.Areas[Triangle]);
	}
}

FBox FCustomNavChunkCropper::ComputeVolumeBounds(const FCustomNavSolidVolume& Volume)
{
	FBox Bounds(ForceInit);
	for (const FVector2D& Point : Volume.Footprint)
	{
		Bounds += FVector(Point.X, Point.Y, Volume.MinZ);
		Bounds += FVector(Point.X, Point.Y, Volume.MaxZ);
	}
	return Bounds;
}
