// Created by Stalker7274

#include "Geometry/CustomNavigationBoxGeometry.h"
#include "Geometry/CustomNavigationConvexHull.h"
#include "Data/Struct/CustomNavigationSolidVolume.h"

/** Builds a closed box with outward-facing triangles (right-hand rule in UE space). */
void FCustomNavBoxGeometry::MakeAxisAlignedBoxTriangles(const FBox& Box, TArray<FVector>& OutVertices, TArray<int32>& OutIndices)
{
	const FVector& Mn = Box.Min;
	const FVector& Mx = Box.Max;
	OutVertices = {
		FVector(Mn.X, Mn.Y, Mn.Z), FVector(Mx.X, Mn.Y, Mn.Z), FVector(Mx.X, Mx.Y, Mn.Z), FVector(Mn.X, Mx.Y, Mn.Z),
		FVector(Mn.X, Mn.Y, Mx.Z), FVector(Mx.X, Mn.Y, Mx.Z), FVector(Mx.X, Mx.Y, Mx.Z), FVector(Mn.X, Mx.Y, Mx.Z),
	};
	OutIndices = {
		4, 5, 6, 4, 6, 7, // top    (+Z)
		0, 2, 1, 0, 3, 2, // bottom (-Z)
		0, 1, 5, 0, 5, 4, // -Y
		2, 3, 7, 2, 7, 6, // +Y
		1, 2, 6, 1, 6, 5, // +X
		3, 0, 4, 3, 4, 7, // -X
	};
}

void FCustomNavBoxGeometry::MakePlaneTriangles(const FVector& Center, const FVector2D& HalfExtent, TArray<FVector>& OutVertices, TArray<int32>& OutIndices)
{
	OutVertices = {
		FVector(Center.X - HalfExtent.X, Center.Y - HalfExtent.Y, Center.Z),
		FVector(Center.X + HalfExtent.X, Center.Y - HalfExtent.Y, Center.Z),
		FVector(Center.X + HalfExtent.X, Center.Y + HalfExtent.Y, Center.Z),
		FVector(Center.X - HalfExtent.X, Center.Y + HalfExtent.Y, Center.Z),
	};
	// Counter-clockwise seen from +Z => normal +Z.
	OutIndices = {0, 1, 2, 0, 2, 3};
}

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
	FCustomNavConvexHull::Compute(Points, OutVolume.Footprint);
	if (OutVolume.Footprint.Num() < MinHullPoints)
	{
		return false;
	}
	OutVolume.MinZ = MinZ;
	OutVolume.MaxZ = MaxZ;
	return true;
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
