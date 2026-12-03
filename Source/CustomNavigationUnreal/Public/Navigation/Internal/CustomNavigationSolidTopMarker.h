// Created by Stalker7274

#pragma once

/**
 * INTERNAL: exported only for automation tests. Not a stable API.
 * The header names Recast types only by forward declaration; Recast is used only in the .cpp.
 */

#include "CoreMinimal.h"

namespace CustomNavRecast
{
struct rcCompactHeightfield;
}

struct FCustomNavCancellation;
struct FCustomNavSnapshotVolume;

/**
 * Removes the spans of solid-top volumes from every cell their footprint overlaps with positive area. Recast's
 * rcMarkConvexPolyArea tests only cell centres, while the rasterized top covers every cell the box touches, so a strip
 * thinner than a cell (or one centred on a cell boundary) would keep a walkable top there. Cells that only share an
 * edge or a corner with the footprint stay untouched.
 *
 * The pass can cover the whole grid, so it is kept cheap per cell: one marker serves all volumes of a build and reuses
 * its polygon buffers, each row of cells clips the footprint once, and only the cells the row covers partly and that
 * still have a span to clear are clipped on their own.
 */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavSolidTopMarker
{
public:
	/** InCancellation may be null; otherwise it is checked once per row of cells. */
	FCustomNavSolidTopMarker(
		CustomNavRecast::rcCompactHeightfield& InChf, const FCustomNavCancellation* InCancellation);

	/**
	 * Marks the spans whose bottom lies within [MinY, MaxY] (Recast space) as null area. Returns false when the build is
	 * cancelled; the volume is then only partly marked.
	 */
	[[nodiscard]] bool Mark(const FCustomNavSnapshotVolume& Volume, float MinY, float MaxY);

private:
	/** Fills Footprint from the volume and returns its bounds. */
	FBox ConvertFootprint(const FCustomNavSnapshotVolume& Volume);

	[[nodiscard]] int32 ToSpanY(float Y) const;

	[[nodiscard]] bool IsCancelled() const;

	void MarkRow(int32 Z, const FBox& FootprintBounds, const FInt32Interval& SpanRange);

	/** X range over which RowPolygon covers row Z from side to side. Invalid when it covers no such range. */
	[[nodiscard]] FDoubleInterval FindCoveredRange(int32 Z) const;

	[[nodiscard]] bool OverlapsCell(int32 X, int32 Z);

	/** First span of the column within SpanRange that is not cleared yet, or INDEX_NONE. */
	[[nodiscard]] int32 FindFirstOpenSpan(int32 CellIndex, const FInt32Interval& SpanRange) const;

	void ClearSpans(int32 CellIndex, int32 FirstSpan, int32 MaxSpanY);

	[[nodiscard]] static double ComputeArea(const TArray<FVector>& Polygon);

	CustomNavRecast::rcCompactHeightfield& Chf;
	const FCustomNavCancellation* Cancellation = nullptr;
	/** Footprint in grid units relative to the heightfield corner: X -> X, Recast z -> Y. */
	TArray<FVector> Footprint;
	/** Part of Footprint within the current row of cells. */
	TArray<FVector> RowPolygon;
	/** Part of RowPolygon within the current cell. */
	TArray<FVector> CellPolygon;
	TArray<FVector> Scratch;
};
