// Created by Stalker7274

#include "Navigation/CustomNavigationConvexSolid.h"
#include "Navigation/CustomNavigationConvexHull.h"
#include "Navigation/CustomNavigationSolidVolume.h"

void FCustomNavConvexSolid::OrientOutward(TConstArrayView<FVector> Vertices, TArrayView<int32> Indices)
{
	if (Indices.Num() == 0 || Vertices.Num() == 0)
	{
		return;
	}
	const FVector Centroid = ComputeCentroid(Vertices);
	for (int32 Index = 0; Index + 2 < Indices.Num(); Index += 3)
	{
		const FVector& A = Vertices[Indices[Index]];
		const FVector& B = Vertices[Indices[Index + 1]];
		const FVector& C = Vertices[Indices[Index + 2]];
		const FVector Normal = FVector::CrossProduct(B - A, C - A);
		const FVector Outward = (A + B + C) / 3.0 - Centroid;
		if (FVector::DotProduct(Normal, Outward) < 0.0)
		{
			Swap(Indices[Index + 1], Indices[Index + 2]);
		}
	}
}

bool FCustomNavConvexSolid::MakeSolidVolume(TConstArrayView<FVector> Vertices, TConstArrayView<int32> Indices,
	const bool bIsObstacleOnly, FCustomNavSolidVolume& OutVolume)
{
	TArray<FVector2D> Points;
	Points.Reserve(Vertices.Num());
	double MinZ = TNumericLimits<double>::Max();
	double MaxZ = TNumericLimits<double>::Lowest();
	for (const FVector& Point : Vertices)
	{
		Points.Add(FVector2D(Point));
		MinZ = FMath::Min(MinZ, Point.Z);
		MaxZ = FMath::Max(MaxZ, Point.Z);
	}
	FCustomNavConvexHull::Compute(Points, OutVolume.Footprint);
	if (OutVolume.Footprint.Num() < MinHullPoints || MaxZ <= MinZ)
	{
		return false;
	}
	OutVolume.MinZ = MinZ;
	OutVolume.MaxZ = MaxZ;
	OutVolume.bSolidTop = bIsObstacleOnly;
	AppendPlanes(Vertices, Indices, OutVolume.Planes);
	return true;
}

void FCustomNavConvexSolid::AppendPlanes(
	TConstArrayView<FVector> Vertices, TConstArrayView<int32> Indices, TArray<FPlane>& OutPlanes)
{
	// A sliver triangle has no reliable normal; the planes of its neighbours bound the body there.
	static constexpr double MinNormalSizeSquared = 1e-8;
	OutPlanes.Reset(Indices.Num() / 3);
	for (int32 Index = 0; Index + 2 < Indices.Num(); Index += 3)
	{
		const FVector& A = Vertices[Indices[Index]];
		const FVector Normal =
			FVector::CrossProduct(Vertices[Indices[Index + 1]] - A, Vertices[Indices[Index + 2]] - A);
		if (Normal.SizeSquared() < MinNormalSizeSquared)
		{
			continue;
		}
		OutPlanes.Emplace(A, Normal.GetUnsafeNormal());
	}
}

FVector FCustomNavConvexSolid::ComputeCentroid(TConstArrayView<FVector> Vertices)
{
	// Average of the distinct corners: inside a convex part, which is all OrientOutward needs. Averaging per triangle
	// corner would weight a vertex by how many triangles share it, which can pull the point out of a thin part.
	FVector Sum = FVector::ZeroVector;
	for (const FVector& Vertex : Vertices)
	{
		Sum += Vertex;
	}
	return Sum / static_cast<double>(Vertices.Num());
}
