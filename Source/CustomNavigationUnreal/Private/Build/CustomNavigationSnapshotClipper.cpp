// Created by Stalker7274

#include "Build/CustomNavigationSnapshotClipper.h"
#include "Geometry/CustomNavigationPolygonClipper.h"
#include "Data/Struct/CustomNavigationSolidVolume.h"
#include "Build/CustomNavigationSnapshot.h"
#include "Data/Struct/CustomNavigationCancellation.h"

namespace CustomNavigationClipperPrivate
{
	/**
	 * Cells of slack around the region kept when geometry is clipped; covers the padding the builder adds around solid
	 * volumes. Applied per axis (CellSize horizontally, CellHeight vertically): one shared margin from the larger cell
	 * would still let a solid reach billions of height cells when CellSize is huge and CellHeight small.
	 */
	static constexpr double ClipMarginCells = 4.0;

	static constexpr int32 MinPolygonPoints = 3;

	static constexpr int32 NumTrianglePoints = 3;

	/** A convex polygon gains at most one vertex per clip plane: four for a footprint, six for a triangle. */
	static constexpr int32 HorizontalClipPlanes = 4;
	static constexpr int32 BoxClipPlanes = 6;

	/** Squared length of the cross product below which a clipped piece counts as degenerate (area < ~0.00005 cm^2). */
	static constexpr double DegenerateCrossSizeSquared = 1e-8;

	/**
	 * Planes closer to vertical than this (about 0.6 degrees) are left out of the height surfaces: their slope would
	 * reach 100 cm per cm and cost float precision, and the footprint already bounds the body there.
	 */
	static constexpr double MinSurfaceNormalZ = 0.01;
}

FCustomNavSnapshotClipper::FCustomNavSnapshotClipper(const FBox& InClipBounds, const FVector& InOrigin)
	: ClipBounds(InClipBounds)
	, Origin(InOrigin)
{
	using namespace CustomNavigationClipperPrivate;
	TrianglePoints.Reserve(NumTrianglePoints);
	ClippedPolygon.Reserve(NumTrianglePoints + BoxClipPlanes);
	ClipScratch.Reserve(NumTrianglePoints + BoxClipPlanes);
}

FBox FCustomNavSnapshotClipper::ComputeClipBounds(const FBox& RegionBounds, const FCustomNavBuildSettings& Settings)
{
	using namespace CustomNavigationClipperPrivate;
	const double HorizontalMargin = GetHorizontalClipMargin(Settings);
	return RegionBounds.ExpandBy(FVector(HorizontalMargin, HorizontalMargin, ClipMarginCells * Settings.CellHeight));
}

double FCustomNavSnapshotClipper::GetHorizontalClipMargin(const FCustomNavBuildSettings& Settings)
{
	return CustomNavigationClipperPrivate::ClipMarginCells * Settings.CellSize;
}

bool FCustomNavSnapshotClipper::ToSnapshotVolume(const FCustomNavSolidVolume& Volume, FCustomNavSnapshotVolume& Out,
	const FCustomNavCancellation* Cancellation) const
{
	using namespace CustomNavigationClipperPrivate;
	const double MinZ = FMath::Max(Volume.MinZ, ClipBounds.Min.Z);
	const double MaxZ = FMath::Min(Volume.MaxZ, ClipBounds.Max.Z);
	if (MaxZ < MinZ)
	{
		return false;
	}
	TArray<FVector> Footprint;
	Footprint.Reserve(Volume.Footprint.Num());
	for (const FVector2D& Point : Volume.Footprint)
	{
		if (IsCancelled(Cancellation))
		{
			return false;
		}
		Footprint.Emplace(Point.X, Point.Y, 0.0);
	}
	TArray<FVector> Polygon;
	TArray<FVector> Scratch;
	Polygon.Reserve(Footprint.Num() + HorizontalClipPlanes);
	Scratch.Reserve(Footprint.Num() + HorizontalClipPlanes);
	FCustomNavPolygonClipper::ClipToBoxXY(Footprint, ClipBounds, Polygon, Scratch, Cancellation);
	if (Polygon.Num() < MinPolygonPoints)
	{
		return false;
	}

	static constexpr int32 FloatsPerPoint = 3;
	Out.Footprint.Reset(Polygon.Num() * FloatsPerPoint);
	for (const FVector& Point : Polygon)
	{
		if (IsCancelled(Cancellation))
		{
			return false;
		}
		const FVector3f R = CustomNavigation::WorldToRecast(FVector(Point.X, Point.Y, Origin.Z), Origin);
		Out.Footprint.Add(R.X);
		Out.Footprint.Add(0.f);
		Out.Footprint.Add(R.Z);
	}
	Out.MinY = static_cast<float>(MinZ - Origin.Z);
	Out.MaxY = static_cast<float>(MaxZ - Origin.Z);
	Out.bSolidTop = Volume.bSolidTop;
	return ConvertPlanes(Volume.Planes, Origin, Out, Cancellation);
}

bool FCustomNavSnapshotClipper::IsCancelled(const FCustomNavCancellation* Cancellation)
{
	return Cancellation != nullptr && Cancellation->IsCancelled();
}

bool FCustomNavSnapshotClipper::ConvertPlanes(TConstArrayView<FPlane> Planes, const FVector& Origin,
	FCustomNavSnapshotVolume& Out, const FCustomNavCancellation* Cancellation)
{
	using namespace CustomNavigationClipperPrivate;
	Out.UpperSurfaces.Reset();
	Out.LowerSurfaces.Reset();
	for (const FPlane& Plane : Planes)
	{
		if (IsCancelled(Cancellation))
		{
			return false;
		}
		const double NormalZ = Plane.Z;
		if (FMath::Abs(NormalZ) < MinSurfaceNormalZ)
		{
			continue;
		}
		// PlaneDot(Origin + (x, z, y)) <= 0 solved for the height y; dividing by a negative NormalZ flips the bound.
		const FVector3f Surface(static_cast<float>(-Plane.X / NormalZ), static_cast<float>(-Plane.Y / NormalZ),
			static_cast<float>(-Plane.PlaneDot(Origin) / NormalZ));
		if (NormalZ > 0.0)
		{
			Out.UpperSurfaces.Add(Surface);
		}
		else
		{
			Out.LowerSurfaces.Add(Surface);
		}
	}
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
	const FVector& A, const FVector& B, const FVector& C, const uint8 Area, FCustomNavBuildSnapshot& Out)
{
	using namespace CustomNavigationClipperPrivate;
	// Most triangles of a large mesh around a small region lie wholly outside it; the box test skips clipping them.
	FBox TriangleBounds(ForceInit);
	TriangleBounds += A;
	TriangleBounds += B;
	TriangleBounds += C;
	if (!TriangleBounds.Intersect(ClipBounds))
	{
		return 0;
	}
	TrianglePoints.Reset();
	TrianglePoints.Add(A);
	TrianglePoints.Add(B);
	TrianglePoints.Add(C);
	FCustomNavPolygonClipper::ClipToBox(TrianglePoints, ClipBounds, ClippedPolygon, ClipScratch);
	if (ClippedPolygon.Num() < MinPolygonPoints)
	{
		return 0;
	}
	const int32 Base = Out.NumVertices();
	for (const FVector& Point : ClippedPolygon)
	{
		AppendVertex(Point, Out);
	}
	const FVector& First = ClippedPolygon[0];
	int32 NumAppended = 0;
	for (int32 Index = 1; Index + 1 < ClippedPolygon.Num(); ++Index)
	{
		const FVector Cross = FVector::CrossProduct(ClippedPolygon[Index] - First, ClippedPolygon[Index + 1] - First);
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
