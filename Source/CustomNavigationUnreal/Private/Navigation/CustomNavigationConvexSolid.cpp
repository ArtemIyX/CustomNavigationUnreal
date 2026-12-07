// Created by Stalker7274

#include "Navigation/CustomNavigationConvexSolid.h"
#include "Navigation/CustomNavigationConvexHull.h"
#include "Navigation/CustomNavigationSolidVolume.h"

void FCustomNavConvexSolid::OrientOutward(TConstArrayView<FVector> Vertices, TArrayView<int32> Indices)
{
	if (Indices.Num() == 0)
	{
		return;
	}
	const FVector Centroid = ComputeCentroid(Vertices, Indices);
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
	const bool bIsObstacleOnly, const double MaxSlopeDegrees, FCustomNavSolidVolume& OutVolume)
{
	TArray<FVector2D> Points;
	Points.Reserve(Indices.Num());
	double MinZ = TNumericLimits<double>::Max();
	double MaxZ = TNumericLimits<double>::Lowest();
	for (const int32 VertexIndex : Indices)
	{
		const FVector& Point = Vertices[VertexIndex];
		Points.Add(FVector2D(Point));
		MinZ = FMath::Min(MinZ, Point.Z);
		MaxZ = FMath::Max(MaxZ, Point.Z);
	}
	FCustomNavConvexHull::Compute(Points, OutVolume.Footprint);
	if (OutVolume.Footprint.Num() < MinHullPoints)
	{
		return false;
	}
	OutVolume.MinZ = MinZ;
	OutVolume.bSolidTop = bIsObstacleOnly;
	OutVolume.MaxZ = bIsObstacleOnly ? MaxZ : FindWalkableTopZ(Vertices, Indices, MaxSlopeDegrees, MaxZ);
	return OutVolume.MaxZ > OutVolume.MinZ;
}

FVector FCustomNavConvexSolid::ComputeCentroid(TConstArrayView<FVector> Vertices, TConstArrayView<int32> Indices)
{
	// Average of the used corners: inside a convex part, which is all OrientOutward needs.
	FVector Sum = FVector::ZeroVector;
	for (const int32 VertexIndex : Indices)
	{
		Sum += Vertices[VertexIndex];
	}
	return Sum / static_cast<double>(Indices.Num());
}

double FCustomNavConvexSolid::FindWalkableTopZ(TConstArrayView<FVector> Vertices, TConstArrayView<int32> Indices,
	const double MaxSlopeDegrees, const double FallbackZ)
{
	// Spans under the lowest walkable top point are inside the part; steeper faces are never walkable, so a part
	// without a walkable face keeps nothing and the volume reaches its top.
	const double MinNormalZ = FMath::Cos(FMath::DegreesToRadians(MaxSlopeDegrees));
	double TopZ = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index + 2 < Indices.Num(); Index += 3)
	{
		const FVector& A = Vertices[Indices[Index]];
		const FVector& B = Vertices[Indices[Index + 1]];
		const FVector& C = Vertices[Indices[Index + 2]];
		const FVector Normal = FVector::CrossProduct(B - A, C - A).GetSafeNormal();
		if (Normal.Z < MinNormalZ)
		{
			continue;
		}
		TopZ = FMath::Min3(TopZ, A.Z, FMath::Min(B.Z, C.Z));
	}
	return TopZ == TNumericLimits<double>::Max() ? FallbackZ : TopZ;
}
