// Created by Stalker7274

#include "Navigation/CustomNavigationSnapshotClipper.h"
#include "Navigation/CustomNavigationConvexHull.h"
#include "Navigation/CustomNavigationPolygonClipper.h"
#include "Navigation/CustomNavigationSolidVolume.h"
#include "Navigation/Internal/CustomNavigationSnapshot.h"

namespace CustomNavigationClipperPrivate
{
	/**
	 * Cells of slack around the region kept when geometry is clipped; covers the padding MarkSolidVolumes adds. Applied
	 * per axis (CellSize horizontally, CellHeight vertically): one shared margin from the larger cell would still let a
	 * solid reach billions of height cells when CellSize is huge and CellHeight small.
	 */
	static constexpr double ClipMarginCells = 4.0;

	/**
	 * Recast marks a solid only in cells whose centre lies in its footprint, while the rasterized top covers every cell
	 * the box touches. Growing obstacle-only footprints by just under half a cell marks exactly the touched cells, so a
	 * strip thinner than a cell cannot slip between cell centres. Just under, so cells that only share an edge stay free.
	 */
	static constexpr double ObstaclePaddingCells = 0.499;

	static constexpr int32 MinPolygonPoints = 3;

	/** Squared length of the cross product below which a clipped piece counts as degenerate (area < ~0.00005 cm^2). */
	static constexpr double DegenerateCrossSizeSquared = 1e-8;
}

FCustomNavSnapshotClipper::FCustomNavSnapshotClipper(
	const FBox& RegionBounds, const FVector& InOrigin, const FCustomNavBuildSettings& Settings)
	: Origin(InOrigin)
{
	using namespace CustomNavigationClipperPrivate;
	const double HorizontalMargin = ClipMarginCells * Settings.CellSize;
	ClipBounds = RegionBounds.ExpandBy(FVector(HorizontalMargin, HorizontalMargin, ClipMarginCells * Settings.CellHeight));
	ObstaclePadding = ObstaclePaddingCells * Settings.CellSize;
}

void FCustomNavSnapshotClipper::PadFootprint(const TArray<FVector2D>& Footprint, TArray<FVector>& OutPolygon) const
{
	static constexpr int32 CornersPerPoint = 4;
	TArray<FVector2D> Points;
	Points.Reserve(Footprint.Num() * CornersPerPoint);
	for (const FVector2D& Point : Footprint)
	{
		Points.Emplace(Point.X - ObstaclePadding, Point.Y - ObstaclePadding);
		Points.Emplace(Point.X + ObstaclePadding, Point.Y - ObstaclePadding);
		Points.Emplace(Point.X + ObstaclePadding, Point.Y + ObstaclePadding);
		Points.Emplace(Point.X - ObstaclePadding, Point.Y + ObstaclePadding);
	}
	TArray<FVector2D> Hull;
	FCustomNavConvexHull::Compute(Points, Hull);
	OutPolygon.Reset(Hull.Num());
	for (const FVector2D& Point : Hull)
	{
		OutPolygon.Emplace(Point.X, Point.Y, 0.0);
	}
}

bool FCustomNavSnapshotClipper::ToSnapshotVolume(const FCustomNavSolidVolume& Volume, FCustomNavSnapshotVolume& Out) const
{
	using namespace CustomNavigationClipperPrivate;
	const double MinZ = FMath::Max(Volume.MinZ, ClipBounds.Min.Z);
	const double MaxZ = FMath::Min(Volume.MaxZ, ClipBounds.Max.Z);
	if (MaxZ < MinZ)
	{
		return false;
	}
	TArray<FVector> Footprint;
	if (Volume.bSolidTop)
	{
		PadFootprint(Volume.Footprint, Footprint);
	}
	else
	{
		Footprint.Reserve(Volume.Footprint.Num());
		for (const FVector2D& Point : Volume.Footprint)
		{
			Footprint.Emplace(Point.X, Point.Y, 0.0);
		}
	}
	TArray<FVector> Polygon;
	FCustomNavPolygonClipper::ClipToBoxXY(Footprint, ClipBounds, Polygon);
	if (Polygon.Num() < MinPolygonPoints)
	{
		return false;
	}

	static constexpr int32 FloatsPerPoint = 3;
	Out.Footprint.Reset(Polygon.Num() * FloatsPerPoint);
	for (const FVector& Point : Polygon)
	{
		const FVector3f R = CustomNavigation::WorldToRecast(FVector(Point.X, Point.Y, Origin.Z), Origin);
		Out.Footprint.Add(R.X);
		Out.Footprint.Add(0.f);
		Out.Footprint.Add(R.Z);
	}
	Out.MinY = static_cast<float>(MinZ - Origin.Z);
	Out.MaxY = static_cast<float>(MaxZ - Origin.Z);
	Out.bSolidTop = Volume.bSolidTop;
	return true;
}

void FCustomNavSnapshotClipper::AppendVertex(const FVector& World, FCustomNavBuildSnapshot& Out) const
{
	// NaN never reaches here: inputs are validated before the snapshot is filled.
	const FVector Clamped = World.BoundToBox(ClipBounds.Min, ClipBounds.Max);
	const FVector3f R = CustomNavigation::WorldToRecast(Clamped, Origin);
	Out.Vertices.Add(R.X);
	Out.Vertices.Add(R.Y);
	Out.Vertices.Add(R.Z);
}

bool FCustomNavSnapshotClipper::IsInside(const FVector& World) const
{
	return ClipBounds.IsInsideOrOn(World);
}

void FCustomNavSnapshotClipper::AppendTriangleIndices(
	const int32 A, const int32 B, const int32 C, const uint8 Area, FCustomNavBuildSnapshot& Out)
{
	Out.Indices.Add(A);
	Out.Indices.Add(C);
	Out.Indices.Add(B);
	Out.TriangleAreas.Add(Area);
}

int32 FCustomNavSnapshotClipper::AppendClippedTriangle(
	const FVector& A, const FVector& B, const FVector& C, const uint8 Area, FCustomNavBuildSnapshot& Out) const
{
	using namespace CustomNavigationClipperPrivate;
	const TArray<FVector> Triangle = {A, B, C};
	TArray<FVector> Polygon;
	FCustomNavPolygonClipper::ClipToBox(Triangle, ClipBounds, Polygon);
	if (Polygon.Num() < MinPolygonPoints)
	{
		return 0;
	}
	const int32 Base = Out.NumVertices();
	for (const FVector& Point : Polygon)
	{
		AppendVertex(Point, Out);
	}
	int32 NumAppended = 0;
	for (int32 Index = 1; Index + 1 < Polygon.Num(); ++Index)
	{
		const FVector Cross = FVector::CrossProduct(Polygon[Index] - Polygon[0], Polygon[Index + 1] - Polygon[0]);
		// A sliver left by the cut is not an input error, so it is dropped without a diagnostic.
		if (Cross.SizeSquared() < DegenerateCrossSizeSquared)
		{
			continue;
		}
		AppendTriangleIndices(Base, Base + Index, Base + Index + 1, Area, Out);
		++NumAppended;
	}
	return NumAppended;
}
