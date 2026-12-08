// Created by Stalker7274

#include "Navigation/CustomNavigationChunkCropper.h"
#include "Navigation/CustomNavigationCroppedChunk.h"
#include "Navigation/CustomNavigationSolidVolume.h"
#include "Navigation/CustomNavigationStaticMeshGeometry.h"

bool FCustomNavChunkCropper::Crop(const FCustomNavStaticMeshGeometry& Geometry, TConstArrayView<uint8> Areas,
	const FBox& KeepBounds, FCustomNavCroppedChunk& Out)
{
	if (!IsWellFormed(Geometry, Areas))
	{
		return false;
	}
	Out.Geometry = FCustomNavStaticMeshGeometry();
	Out.Areas.Reset();
	CropTriangles(Geometry, Areas, KeepBounds, Out);
	for (const FCustomNavSolidVolume& Volume : Geometry.SolidVolumes)
	{
		if (ComputeVolumeBounds(Volume).Intersect(KeepBounds))
		{
			Out.Geometry.SolidVolumes.Add(Volume);
		}
	}
	return true;
}

bool FCustomNavChunkCropper::IsWellFormed(const FCustomNavStaticMeshGeometry& Geometry, TConstArrayView<uint8> Areas)
{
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

void FCustomNavChunkCropper::CropTriangles(const FCustomNavStaticMeshGeometry& Geometry, TConstArrayView<uint8> Areas,
	const FBox& KeepBounds, FCustomNavCroppedChunk& Out)
{
	const TArray<FVector>& Vertices = Geometry.Vertices;
	const TArray<int32>& Indices = Geometry.Indices;
	const bool bHasAreas = !Areas.IsEmpty();
	TArray<int32> VertexRemap;
	VertexRemap.Init(INDEX_NONE, Vertices.Num());
	for (int32 First = 0; First + TrianglePoints <= Indices.Num(); First += TrianglePoints)
	{
		const int32 A = Indices[First];
		const int32 B = Indices[First + 1];
		const int32 C = Indices[First + 2];
		FBox TriangleBounds(Vertices[A], Vertices[A]);
		TriangleBounds += Vertices[B];
		TriangleBounds += Vertices[C];
		if (!TriangleBounds.Intersect(KeepBounds))
		{
			continue;
		}
		Out.Geometry.Indices.Add(RemapVertex(Geometry, A, VertexRemap, Out));
		Out.Geometry.Indices.Add(RemapVertex(Geometry, B, VertexRemap, Out));
		Out.Geometry.Indices.Add(RemapVertex(Geometry, C, VertexRemap, Out));
		if (bHasAreas)
		{
			Out.Areas.Add(Areas[First / TrianglePoints]);
		}
	}
}

int32 FCustomNavChunkCropper::RemapVertex(const FCustomNavStaticMeshGeometry& Geometry, const int32 Vertex,
	TArray<int32>& VertexRemap, FCustomNavCroppedChunk& Out)
{
	int32& Remapped = VertexRemap[Vertex];
	if (Remapped == INDEX_NONE)
	{
		Remapped = Out.Geometry.Vertices.Add(Geometry.Vertices[Vertex]);
	}
	return Remapped;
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
