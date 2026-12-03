// Created by Stalker7274

#include "Navigation/Internal/CustomNavigationSolidTopMarker.h"
#include "Navigation/CustomNavigationPolygonClipper.h"
#include "Navigation/Internal/CustomNavigationRecastBuilder.h"
#include "Navigation/Internal/CustomNavigationSnapshotVolume.h"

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
	const FBox Bounds = ConvertFootprint(Volume);
	const int32 Capacity = Footprint.Num() + MaxAddedClipPoints;
	RowPolygon.Reserve(Capacity);
	CellPolygon.Reserve(Capacity);
	Scratch.Reserve(Capacity);
	const FInt32Interval SpanRange(ToSpanY(MinY), ToSpanY(MaxY));
	// The snapshot clipped the footprint to the region plus a few cells, so these casts are in range. A row that only
	// touches the top edge of the footprint is left out.
	const int32 MinZ = FMath::Max(0, FMath::FloorToInt32(Bounds.Min.Y));
	const int32 MaxZ = FMath::Min(Chf.height - 1, FMath::CeilToInt32(Bounds.Max.Y) - 1);
	for (int32 Z = MinZ; Z <= MaxZ; ++Z)
	{
		if (IsCancelled())
		{
			return false;
		}
		MarkRow(Z, Bounds, SpanRange);
	}
	return true;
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
	using namespace CustomNavigationSolidTopPrivate;
	// The strip spans the footprint's own X extent, so only its two Y sides cut.
	const FBox Strip(FVector(FootprintBounds.Min.X, Z, 0.0), FVector(FootprintBounds.Max.X, Z + 1, 0.0));
	FCustomNavPolygonClipper::ClipToBoxXY(Footprint, Strip, RowPolygon, Scratch);
	// No cell of the row overlaps the footprint by more than the whole row does.
	if (ComputeArea(RowPolygon) <= MinOverlapCellFraction)
	{
		return;
	}
	const FBox RowBounds(RowPolygon);
	const FDoubleInterval CoveredRange = FindCoveredRange(Z);
	const int32 MinX = FMath::Max(0, FMath::FloorToInt32(RowBounds.Min.X));
	const int32 MaxX = FMath::Min(Chf.width - 1, FMath::CeilToInt32(RowBounds.Max.X) - 1);
	const int32 RowStart = Z * Chf.width;
	for (int32 X = MinX; X <= MaxX; ++X)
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
