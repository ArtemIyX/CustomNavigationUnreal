// Created by Stalker7274

#include "Navigation/CustomNavigationBoxGeometry.h"
#include "Navigation/CustomNavigationSolidVolume.h"

FVector FCustomNavBoxGeometry::GetCornerSign(const int32 Corner)
{
	// Same corner order as FCustomNavGeometryCollector::AddBox: bottom ring CCW from (-,-), then the top ring.
	static constexpr double SignX[NumCorners] = {-1.0, 1.0, 1.0, -1.0, -1.0, 1.0, 1.0, -1.0};
	static constexpr double SignY[NumCorners] = {-1.0, -1.0, 1.0, 1.0, -1.0, -1.0, 1.0, 1.0};
	static constexpr double SignZ[NumCorners] = {-1.0, -1.0, -1.0, -1.0, 1.0, 1.0, 1.0, 1.0};
	return FVector(SignX[Corner], SignY[Corner], SignZ[Corner]);
}

void FCustomNavBoxGeometry::MakeTriangles(
	const FTransform& BoxToWorld, const FVector& Extent, TArray<FVector>& OutVertices, TArray<int32>& OutIndices)
{
	static constexpr int32 NumBoxIndices = 36;
	static constexpr int32 BoxIndices[NumBoxIndices] = {
		4,
		5,
		6,
		4,
		6,
		7, // top    (+Z)
		0,
		2,
		1,
		0,
		3,
		2, // bottom (-Z)
		0,
		1,
		5,
		0,
		5,
		4, // -Y
		2,
		3,
		7,
		2,
		7,
		6, // +Y
		1,
		2,
		6,
		1,
		6,
		5, // +X
		3,
		0,
		4,
		3,
		4,
		7, // -X
	};

	OutVertices.Reset(NumCorners);
	for (int32 Corner = 0; Corner < NumCorners; ++Corner)
	{
		OutVertices.Add(BoxToWorld.TransformPosition(GetCornerSign(Corner) * Extent));
	}

	// A mirroring transform turns outward faces inward; swapping two indices per triangle turns them back.
	const bool bIsMirrored = BoxToWorld.GetDeterminant() < 0.0;
	OutIndices.Reset(NumBoxIndices);
	for (int32 Index = 0; Index < NumBoxIndices; Index += 3)
	{
		OutIndices.Add(BoxIndices[Index]);
		OutIndices.Add(bIsMirrored ? BoxIndices[Index + 2] : BoxIndices[Index + 1]);
		OutIndices.Add(bIsMirrored ? BoxIndices[Index + 1] : BoxIndices[Index + 2]);
	}
}

int32 FCustomNavBoxGeometry::FindVerticalAxis(const FTransform& BoxToWorld)
{
	const FQuat Rotation = BoxToWorld.GetRotation();
	const FVector Axes[NumAxes] = {Rotation.GetAxisX(), Rotation.GetAxisY(), Rotation.GetAxisZ()};
	for (int32 Axis = 0; Axis < NumAxes; ++Axis)
	{
		if (FVector2D(Axes[Axis]).Size() <= MaxVerticalAxisTiltSine)
		{
			return Axis;
		}
	}
	return INDEX_NONE;
}

bool FCustomNavBoxGeometry::MakeSolidVolume(
	const FTransform& BoxToWorld, const FVector& Extent, FCustomNavSolidVolume& OutVolume)
{
	const int32 VerticalAxis = FindVerticalAxis(BoxToWorld);
	if (VerticalAxis == INDEX_NONE)
	{
		return false;
	}

	const FVector Center = BoxToWorld.GetLocation();
	const FVector HalfAxes[NumAxes] = {
		BoxToWorld.TransformVector(FVector(Extent.X, 0.0, 0.0)),
		BoxToWorld.TransformVector(FVector(0.0, Extent.Y, 0.0)),
		BoxToWorld.TransformVector(FVector(0.0, 0.0, Extent.Z)),
	};
	const FVector& Up = HalfAxes[VerticalAxis];
	const FVector& SideB = HalfAxes[(VerticalAxis + 1) % NumAxes];
	const FVector& SideC = HalfAxes[(VerticalAxis + 2) % NumAxes];

	OutVolume.Footprint.Reset(4);
	OutVolume.Footprint.Add(FVector2D(Center + SideB + SideC));
	OutVolume.Footprint.Add(FVector2D(Center - SideB + SideC));
	OutVolume.Footprint.Add(FVector2D(Center - SideB - SideC));
	OutVolume.Footprint.Add(FVector2D(Center + SideB - SideC));
	const double HalfHeight = FMath::Abs(Up.Z);
	OutVolume.MinZ = Center.Z - HalfHeight;
	OutVolume.MaxZ = Center.Z + HalfHeight;
	return true;
}

bool FCustomNavBoxGeometry::MakeHullVolume(
	const FTransform& BoxToWorld, const FVector& Extent, FCustomNavSolidVolume& OutVolume)
{
	static constexpr int32 MinHullPoints = 3;
	TArray<FVector2D> Points;
	Points.Reserve(NumCorners);
	double MinZ = TNumericLimits<double>::Max();
	double MaxZ = TNumericLimits<double>::Lowest();
	for (int32 Corner = 0; Corner < NumCorners; ++Corner)
	{
		const FVector Point = BoxToWorld.TransformPosition(GetCornerSign(Corner) * Extent);
		Points.Add(FVector2D(Point));
		MinZ = FMath::Min(MinZ, Point.Z);
		MaxZ = FMath::Max(MaxZ, Point.Z);
	}
	ComputeConvexHull(Points, OutVolume.Footprint);
	if (OutVolume.Footprint.Num() < MinHullPoints)
	{
		return false;
	}
	OutVolume.MinZ = MinZ;
	OutVolume.MaxZ = MaxZ;
	return true;
}

double FCustomNavBoxGeometry::Cross(const FVector2D& Origin, const FVector2D& A, const FVector2D& B)
{
	return (A.X - Origin.X) * (B.Y - Origin.Y) - (A.Y - Origin.Y) * (B.X - Origin.X);
}

bool FCustomNavBoxGeometry::IsLexicallyLess(const FVector2D& A, const FVector2D& B)
{
	return A.X < B.X || (A.X == B.X && A.Y < B.Y);
}

void FCustomNavBoxGeometry::ComputeConvexHull(TArray<FVector2D>& Points, TArray<FVector2D>& OutHull)
{
	Points.Sort(&FCustomNavBoxGeometry::IsLexicallyLess);
	const int32 Num = Points.Num();
	OutHull.Reset(Num + 1);
	// Lower chain left to right, then upper chain right to left; a non-left turn drops the middle point.
	for (int32 Index = 0; Index < Num; ++Index)
	{
		while (OutHull.Num() >= 2 && Cross(OutHull[OutHull.Num() - 2], OutHull.Last(), Points[Index]) <= 0.0)
		{
			OutHull.Pop(EAllowShrinking::No);
		}
		OutHull.Add(Points[Index]);
	}
	const int32 LowerNum = OutHull.Num() + 1;
	for (int32 Index = Num - 2; Index >= 0; --Index)
	{
		while (OutHull.Num() >= LowerNum && Cross(OutHull[OutHull.Num() - 2], OutHull.Last(), Points[Index]) <= 0.0)
		{
			OutHull.Pop(EAllowShrinking::No);
		}
		OutHull.Add(Points[Index]);
	}
	// The last point repeats the first one.
	if (OutHull.Num() > 1)
	{
		OutHull.Pop(EAllowShrinking::No);
	}
}

FBox FCustomNavBoxGeometry::ComputeBounds(const FTransform& BoxToWorld, const FVector& Extent)
{
	FBox Bounds(ForceInit);
	for (int32 Corner = 0; Corner < NumCorners; ++Corner)
	{
		Bounds += BoxToWorld.TransformPosition(GetCornerSign(Corner) * Extent);
	}
	return Bounds;
}
