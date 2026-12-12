// Created by Stalker7274

#include "Navigation/Internal/CustomNavigationTriangleBlocks.h"
#include "Navigation/CustomNavigationStaticMeshGeometry.h"

FCustomNavTriangleBlocks::FCustomNavTriangleBlocks(const FCustomNavStaticMeshGeometry& Geometry)
	: NumTriangles(Geometry.Indices.Num() / TrianglePoints)
{
	const int32 NumBlocks = FMath::DivideAndRoundUp(NumTriangles, TrianglesPerBlock);
	Blocks.Reserve(NumBlocks);
	for (int32 Block = 0; Block < NumBlocks; ++Block)
	{
		Blocks.Add(ComputeBlockBounds(Geometry, Block));
	}
}

FBox FCustomNavTriangleBlocks::ComputeBlockBounds(const FCustomNavStaticMeshGeometry& Geometry, const int32 Block) const
{
	const int32 FirstIndex = GetFirstTriangle(Block) * TrianglePoints;
	const int32 EndIndex = GetEndTriangle(Block) * TrianglePoints;
	FVector Min = Geometry.Vertices[Geometry.Indices[FirstIndex]];
	FVector Max = Min;
	FVector Sum = FVector::ZeroVector;
	for (int32 Index = FirstIndex; Index < EndIndex; ++Index)
	{
		const FVector& Corner = Geometry.Vertices[Geometry.Indices[Index]];
		Min = FVector::Min(Min, Corner);
		Max = FVector::Max(Max, Corner);
		Sum += Corner;
	}
	// A non-finite corner may be lost in Min and Max but never in the sum. No bounds describe its triangle, so the block
	// touches everything and the crop tests each of its triangles.
	if (Sum.ContainsNaN())
	{
		return FBox(FVector(TNumericLimits<double>::Lowest()), FVector(TNumericLimits<double>::Max()));
	}
	return FBox(Min, Max);
}
