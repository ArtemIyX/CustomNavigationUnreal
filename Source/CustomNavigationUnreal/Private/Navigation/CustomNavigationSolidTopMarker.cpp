// Created by Stalker7274

#include "Navigation/CustomNavigationSolidTopMarker.h"
#include "Navigation/CustomNavigationPolygonClipper.h"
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
	static constexpr int32 RecastDepthAxis = 2;
	static constexpr int32 MinPolygonPoints = 3;
}

double FCustomNavSolidTopMarker::ComputeOverlapArea(const TArray<FVector>& Footprint, const FBox& Cell)
{
	using namespace CustomNavigationSolidTopPrivate;
	TArray<FVector> Overlap;
	FCustomNavPolygonClipper::ClipToBoxXY(Footprint, Cell, Overlap);
	if (Overlap.Num() < MinPolygonPoints)
	{
		return 0.0;
	}
	double TwiceArea = 0.0;
	for (int32 Index = 0; Index < Overlap.Num(); ++Index)
	{
		const FVector& A = Overlap[Index];
		const FVector& B = Overlap[(Index + 1) % Overlap.Num()];
		TwiceArea += A.X * B.Y - B.X * A.Y;
	}
	return FMath::Abs(TwiceArea) * 0.5;
}

void FCustomNavSolidTopMarker::MarkColumn(
	const int32 X, const int32 Z, const int32 MinSpanY, const int32 MaxSpanY, rcCompactHeightfield& Chf)
{
	const rcCompactCell& Cell = Chf.cells[X + Z * Chf.width];
	const int32 End = static_cast<int32>(Cell.index + Cell.count);
	for (int32 Index = static_cast<int32>(Cell.index); Index < End; ++Index)
	{
		const int32 SpanY = static_cast<int32>(Chf.spans[Index].y);
		if (SpanY >= MinSpanY && SpanY <= MaxSpanY)
		{
			Chf.areas[Index] = RC_NULL_AREA;
		}
	}
}

void FCustomNavSolidTopMarker::Mark(const FCustomNavSnapshotVolume& Volume, const float MinY, const float MaxY, rcCompactHeightfield& Chf)
{
	using namespace CustomNavigationSolidTopPrivate;
	const double CellSize = Chf.cs;
	const double OriginX = Chf.bmin[0];
	const double OriginZ = Chf.bmin[RecastDepthAxis];
	// Footprint in grid units relative to the heightfield corner: X -> X, Recast z -> Y.
	TArray<FVector> Footprint;
	Footprint.Reserve(Volume.NumFootprintVertices());
	FBox Bounds(ForceInit);
	for (int32 Point = 0; Point < Volume.NumFootprintVertices(); ++Point)
	{
		const FVector GridPoint((Volume.Footprint[Point * FloatsPerPoint] - OriginX) / CellSize,
			(Volume.Footprint[Point * FloatsPerPoint + RecastDepthAxis] - OriginZ) / CellSize, 0.0);
		Footprint.Add(GridPoint);
		Bounds += GridPoint;
	}
	// The snapshot clipped the footprint to the region plus a few cells, so these casts are in range.
	const int32 MinX = FMath::Max(0, FMath::FloorToInt32(Bounds.Min.X));
	const int32 MaxX = FMath::Min(Chf.width - 1, FMath::FloorToInt32(Bounds.Max.X));
	const int32 MinZ = FMath::Max(0, FMath::FloorToInt32(Bounds.Min.Y));
	const int32 MaxZ = FMath::Min(Chf.height - 1, FMath::FloorToInt32(Bounds.Max.Y));
	const int32 MinSpanY = FMath::FloorToInt32((MinY - Chf.bmin[1]) / Chf.ch);
	const int32 MaxSpanY = FMath::FloorToInt32((MaxY - Chf.bmin[1]) / Chf.ch);
	for (int32 Z = MinZ; Z <= MaxZ; ++Z)
	{
		for (int32 X = MinX; X <= MaxX; ++X)
		{
			const FBox Cell(FVector(X, Z, 0.0), FVector(X + 1, Z + 1, 0.0));
			if (ComputeOverlapArea(Footprint, Cell) > MinOverlapCellFraction)
			{
				MarkColumn(X, Z, MinSpanY, MaxSpanY, Chf);
			}
		}
	}
}
