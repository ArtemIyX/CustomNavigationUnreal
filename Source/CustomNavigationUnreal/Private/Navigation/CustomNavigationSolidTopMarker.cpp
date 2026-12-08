// Created by Stalker7274

#include "Navigation/Internal/CustomNavigationSolidTopMarker.h"
#include "Navigation/CustomNavigationPolygonClipper.h"
#include "Navigation/Internal/CustomNavigationRecastBuilder.h"
#include "Navigation/Internal/CustomNavigationSnapshotVolume.h"
#include "Navigation/Internal/CustomNavigationVolumeMarkRange.h"

THIRD_PARTY_INCLUDES_START
#include "Recast/Recast.h"
THIRD_PARTY_INCLUDES_END

using namespace CustomNavRecast;

namespace CustomNavigationSolidTopPrivate
{
/** Overlap below this fraction of a cell counts as touching only (rounding of a shared edge). */
static constexpr double MinOverlapCellFraction = 1e-6;
static constexpr int32 FloatsPerPoint = 3;
static constexpr int32 RecastHeightAxis = 1;
static constexpr int32 RecastDepthAxis = 2;
static constexpr int32 MinPolygonPoints = 3;
/** A convex polygon gains at most one vertex per clip plane; the row and the cell cut along four planes in all. */
static constexpr int32 MaxAddedClipPoints = 4;
/** Centre of a cell relative to its corner, in grid units. */
static constexpr double HalfCell = 0.5;
}

FCustomNavSolidTopMarker::FCustomNavSolidTopMarker(
	rcCompactHeightfield& InChf, const FCustomNavCancellation* InCancellation)
	: Chf(InChf)
	, Cancellation(InCancellation)
{
}

bool FCustomNavSolidTopMarker::Mark(const FCustomNavSnapshotVolume& Volume, const float MinY, const float MaxY)
{
	using namespace CustomNavigationSolidTopPrivate;
	if (Volume.NumFootprintVertices() < MinPolygonPoints)
	{
		return true;
	}
	const FBox Bounds = PrepareFootprint(Volume);
	const FInt32Interval SpanRange(ToSpanY(MinY), ToSpanY(MaxY));
	const FInt32Interval Rows = FindRows(Bounds);
	for (int32 Z = Rows.Min; Z <= Rows.Max; ++Z)
	{
		if (IsCancelled())
		{
			return false;
		}
		MarkRow(Z, Bounds, SpanRange);
	}
	return true;
}

bool FCustomNavSolidTopMarker::MarkSurfaces(
	const FCustomNavSnapshotVolume& Volume, const FCustomNavVolumeMarkRange& Range)
{
	using namespace CustomNavigationSolidTopPrivate;
	if (Volume.NumFootprintVertices() < MinPolygonPoints)
	{
		return true;
	}
	const FBox Bounds = PrepareFootprint(Volume);
	const FInt32Interval Rows = FindRows(Bounds);
	for (int32 Z = Rows.Min; Z <= Rows.Max; ++Z)
	{
		if (IsCancelled())
		{
			return false;
		}
		MarkSurfaceRow(Z, Bounds, Volume, Range);
	}
	return true;
}

FBox FCustomNavSolidTopMarker::PrepareFootprint(const FCustomNavSnapshotVolume& Volume)
{
	using namespace CustomNavigationSolidTopPrivate;
	const FBox Bounds = ConvertFootprint(Volume);
	const int32 Capacity = Footprint.Num() + MaxAddedClipPoints;
	RowPolygon.Reserve(Capacity);
	CellPolygon.Reserve(Capacity);
	Scratch.Reserve(Capacity);
	return Bounds;
}

FInt32Interval FCustomNavSolidTopMarker::FindRows(const FBox& FootprintBounds) const
{
	// The snapshot clipped the footprint to the region plus a few cells, so these casts are in range.
	return FInt32Interval(FMath::Max(0, FMath::FloorToInt32(FootprintBounds.Min.Y)),
		FMath::Min(Chf.height - 1, FMath::CeilToInt32(FootprintBounds.Max.Y) - 1));
}

FInt32Interval FCustomNavSolidTopMarker::FindColumns(const FBox& Bounds) const
{
	return FInt32Interval(FMath::Max(0, FMath::FloorToInt32(Bounds.Min.X)),
		FMath::Min(Chf.width - 1, FMath::CeilToInt32(Bounds.Max.X) - 1));
}

bool FCustomNavSolidTopMarker::ClipRow(const int32 Z, const FBox& FootprintBounds)
{
	using namespace CustomNavigationSolidTopPrivate;
	// The strip spans the footprint's own X extent, so only its two Y sides cut.
	const FBox Strip(FVector(FootprintBounds.Min.X, Z, 0.0), FVector(FootprintBounds.Max.X, Z + 1, 0.0));
	FCustomNavPolygonClipper::ClipToBoxXY(Footprint, Strip, RowPolygon, Scratch);
	// No cell of the row overlaps the footprint by more than the whole row does.
	return ComputeArea(RowPolygon) > MinOverlapCellFraction;
}

FBox FCustomNavSolidTopMarker::ConvertFootprint(const FCustomNavSnapshotVolume& Volume)
{
	using namespace CustomNavigationSolidTopPrivate;
	const double CellSize = Chf.cs;
	const double OriginX = Chf.bmin[0];
	const double OriginZ = Chf.bmin[RecastDepthAxis];
	const int32 NumPoints = Volume.NumFootprintVertices();
	Footprint.Reset(NumPoints);
	FBox Bounds(ForceInit);
	for (int32 Point = 0; Point < NumPoints; ++Point)
	{
		const FVector GridPoint((Volume.Footprint[Point * FloatsPerPoint] - OriginX) / CellSize,
			(Volume.Footprint[Point * FloatsPerPoint + RecastDepthAxis] - OriginZ) / CellSize, 0.0);
		Footprint.Add(GridPoint);
		Bounds += GridPoint;
	}
	return Bounds;
}

int32 FCustomNavSolidTopMarker::ToSpanY(const float Y) const
{
	using namespace CustomNavigationSolidTopPrivate;
	return FMath::FloorToInt32((Y - Chf.bmin[RecastHeightAxis]) / Chf.ch);
}

bool FCustomNavSolidTopMarker::IsCancelled() const
{
	return Cancellation != nullptr && Cancellation->IsCancelled();
}

void FCustomNavSolidTopMarker::MarkRow(const int32 Z, const FBox& FootprintBounds, const FInt32Interval& SpanRange)
{
	if (!ClipRow(Z, FootprintBounds))
	{
		return;
	}
	const FDoubleInterval CoveredRange = FindCoveredRange(Z);
	const FInt32Interval Columns = FindColumns(FBox(RowPolygon));
	const int32 RowStart = Z * Chf.width;
	for (int32 X = Columns.Min; X <= Columns.Max; ++X)
	{
		const int32 CellIndex = RowStart + X;
		const int32 FirstSpan = FindFirstOpenSpan(CellIndex, SpanRange);
		if (FirstSpan == INDEX_NONE)
		{
			continue;
		}
		const bool bIsCovered = CoveredRange.Contains(X) && CoveredRange.Contains(X + 1);
		if (bIsCovered || OverlapsCell(X, Z))
		{
			ClearSpans(CellIndex, FirstSpan, SpanRange.Max);
		}
	}
}

void FCustomNavSolidTopMarker::MarkSurfaceRow(const int32 Z, const FBox& FootprintBounds,
	const FCustomNavSnapshotVolume& Volume, const FCustomNavVolumeMarkRange& Range)
{
	if (!ClipRow(Z, FootprintBounds))
	{
		return;
	}
	const FDoubleInterval CoveredRange = FindCoveredRange(Z);
	const FInt32Interval Columns = FindColumns(FBox(RowPolygon));
	const int32 RowStart = Z * Chf.width;
	for (int32 X = Columns.Min; X <= Columns.Max; ++X)
	{
		FVector2D Sample;
		if (!FindSamplePoint(X, Z, CoveredRange, Range.bCoverPartialCells, Sample))
		{
			continue;
		}
		FInt32Interval SpanRange;
		if (!FindColumnRange(Volume, Range, Sample, SpanRange))
		{
			continue;
		}
		const int32 CellIndex = RowStart + X;
		const int32 FirstSpan = FindFirstOpenSpan(CellIndex, SpanRange);
		if (FirstSpan != INDEX_NONE)
		{
			ClearSpans(CellIndex, FirstSpan, SpanRange.Max);
		}
	}
}

bool FCustomNavSolidTopMarker::FindSamplePoint(const int32 X, const int32 Z, const FDoubleInterval& CoveredRange,
	const bool bCoverPartialCells, FVector2D& OutPoint)
{
	using namespace CustomNavigationSolidTopPrivate;
	const FVector2D Centre(X + HalfCell, Z + HalfCell);
	// The centre lies within the row strip, so it is inside the row polygon exactly when it is inside the footprint.
	if (!bCoverPartialCells)
	{
		OutPoint = Centre;
		return IsInsideConvex(RowPolygon, Centre);
	}
	if (CoveredRange.Contains(X) && CoveredRange.Contains(X + 1))
	{
		OutPoint = Centre;
		return true;
	}
	if (!OverlapsCell(X, Z))
	{
		return false;
	}
	OutPoint = ComputeCentroid(CellPolygon);
	return true;
}

bool FCustomNavSolidTopMarker::FindColumnRange(const FCustomNavSnapshotVolume& Volume,
	const FCustomNavVolumeMarkRange& Range, const FVector2D& GridPoint, FInt32Interval& OutRange) const
{
	using namespace CustomNavigationSolidTopPrivate;
	const float X = Chf.bmin[0] + static_cast<float>(GridPoint.X) * Chf.cs;
	const float Z = Chf.bmin[RecastDepthAxis] + static_cast<float>(GridPoint.Y) * Chf.cs;
	// Clamped to the clipped prism, so the span indices below stay in range however steep a surface is.
	float Bottom = Volume.MinY;
	for (const FVector3f& Surface : Volume.LowerSurfaces)
	{
		Bottom = FMath::Max(Bottom, EvaluateSurface(Surface, X, Z));
	}
	float Top = Volume.MaxY;
	for (const FVector3f& Surface : Volume.UpperSurfaces)
	{
		Top = FMath::Min(Top, EvaluateSurface(Surface, X, Z));
	}
	if (Top < Bottom)
	{
		return false;
	}
	const float MinY = Bottom - Range.BottomPadding;
	const float MaxY = Top + Range.TopOffset;
	if (MaxY < MinY)
	{
		return false;
	}
	OutRange = FInt32Interval(ToSpanY(MinY), ToSpanY(MaxY));
	return true;
}

bool FCustomNavSolidTopMarker::IsInsideConvex(const TArray<FVector>& Polygon, const FVector2D& Point)
{
	using namespace CustomNavigationSolidTopPrivate;
	const int32 Num = Polygon.Num();
	if (Num < MinPolygonPoints)
	{
		return false;
	}
	// Either winding: inside (or on the edge) when the point is on no two opposite sides of the edges.
	uint8 bHasPositive = false;
	uint8 bHasNegative = false;
	for (int32 Index = 0; Index < Num; ++Index)
	{
		const FVector2D A(Polygon[Index]);
		const FVector2D B(Polygon[(Index + 1) % Num]);
		const double Cross = FVector2D::CrossProduct(B - A, Point - A);
		bHasPositive |= Cross > 0.0;
		bHasNegative |= Cross < 0.0;
	}
	return !(bHasPositive && bHasNegative);
}

FVector2D FCustomNavSolidTopMarker::ComputeCentroid(const TArray<FVector>& Polygon)
{
	// Average of the corners: inside a convex polygon, which is all a sample point needs.
	FVector2D Sum = FVector2D::ZeroVector;
	for (const FVector& Point : Polygon)
	{
		Sum += FVector2D(Point);
	}
	return Sum / static_cast<double>(FMath::Max(1, Polygon.Num()));
}

float FCustomNavSolidTopMarker::EvaluateSurface(const FVector3f& Surface, const float X, const float Z)
{
	return Surface.X * X + Surface.Y * Z + Surface.Z;
}

FDoubleInterval FCustomNavSolidTopMarker::FindCoveredRange(const int32 Z) const
{
	// Within the strip, a convex polygon covers the column at x from side to side exactly when it holds both (x, Z) and
	// (x, Z + 1). Its points on a side are the vertices lying on it, which the clip places there exactly.
	const double BottomY = Z;
	const double TopY = Z + 1;
	FDoubleInterval BottomRange;
	FDoubleInterval TopRange;
	for (const FVector& Point : RowPolygon)
	{
		if (Point.Y == BottomY)
		{
			BottomRange.Include(Point.X);
		}
		else if (Point.Y == TopY)
		{
			TopRange.Include(Point.X);
		}
	}
	return Intersect(BottomRange, TopRange);
}

bool FCustomNavSolidTopMarker::OverlapsCell(const int32 X, const int32 Z)
{
	using namespace CustomNavigationSolidTopPrivate;
	const FBox Cell(FVector(X, Z, 0.0), FVector(X + 1, Z + 1, 0.0));
	FCustomNavPolygonClipper::ClipToBoxXY(RowPolygon, Cell, CellPolygon, Scratch);
	return ComputeArea(CellPolygon) > MinOverlapCellFraction;
}

int32 FCustomNavSolidTopMarker::FindFirstOpenSpan(const int32 CellIndex, const FInt32Interval& SpanRange) const
{
	const rcCompactCell& Cell = Chf.cells[CellIndex];
	const int32 End = static_cast<int32>(Cell.index + Cell.count);
	// The spans of a column go from the bottom up, so the search ends at the first one above the range.
	for (int32 SpanIndex = static_cast<int32>(Cell.index); SpanIndex < End; ++SpanIndex)
	{
		const int32 SpanY = Chf.spans[SpanIndex].y;
		if (SpanY > SpanRange.Max)
		{
			return INDEX_NONE;
		}
		if (SpanY >= SpanRange.Min && Chf.areas[SpanIndex] != RC_NULL_AREA)
		{
			return SpanIndex;
		}
	}
	return INDEX_NONE;
}

void FCustomNavSolidTopMarker::ClearSpans(const int32 CellIndex, const int32 FirstSpan, const int32 MaxSpanY)
{
	const rcCompactCell& Cell = Chf.cells[CellIndex];
	const int32 End = static_cast<int32>(Cell.index + Cell.count);
	for (int32 SpanIndex = FirstSpan; SpanIndex < End && Chf.spans[SpanIndex].y <= MaxSpanY; ++SpanIndex)
	{
		Chf.areas[SpanIndex] = RC_NULL_AREA;
	}
}

double FCustomNavSolidTopMarker::ComputeArea(const TArray<FVector>& Polygon)
{
	using namespace CustomNavigationSolidTopPrivate;
	const int32 Num = Polygon.Num();
	if (Num < MinPolygonPoints)
	{
		return 0.0;
	}
	// Relative to the first point, so cells far from the grid corner keep the precision the tolerance needs.
	const FVector& Origin = Polygon[0];
	double TwiceArea = 0.0;
	for (int32 Index = 1; Index + 1 < Num; ++Index)
	{
		const FVector A = Polygon[Index] - Origin;
		const FVector B = Polygon[Index + 1] - Origin;
		TwiceArea += A.X * B.Y - B.X * A.Y;
	}
	return FMath::Abs(TwiceArea) * 0.5;
}
