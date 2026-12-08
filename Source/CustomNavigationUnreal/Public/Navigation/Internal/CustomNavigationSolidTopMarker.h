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
struct FCustomNavVolumeMarkRange;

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

	/**
	 * Marks the spans inside a convex solid with height surfaces (see FCustomNavSnapshotVolume::UpperSurfaces): in each
	 * column, those whose bottom lies between the solid's lower and upper surface there, widened by Range. Partly
	 * covered cells are sampled inside the footprint, so a cell at its edge never takes the height of empty space.
	 * Returns false when the build is cancelled; the volume is then only partly marked.
	 */
	[[nodiscard]] bool MarkSurfaces(const FCustomNavSnapshotVolume& Volume, const FCustomNavVolumeMarkRange& Range);

private:
	/** Fills Footprint from the volume, sizes the buffers and returns the footprint bounds. */
	FBox PrepareFootprint(const FCustomNavSnapshotVolume& Volume);

	/** Fills Footprint from the volume and returns its bounds. */
	FBox ConvertFootprint(const FCustomNavSnapshotVolume& Volume);

	/** Rows of cells the footprint bounds reach, within the grid. A row that only touches the top edge is left out. */
	[[nodiscard]] FInt32Interval FindRows(const FBox& FootprintBounds) const;

	/** Columns of cells the bounds reach, within the grid. */
	[[nodiscard]] FInt32Interval FindColumns(const FBox& Bounds) const;

	/** Clips the footprint to row Z into RowPolygon. Returns false when the row overlaps it by no area. */
	[[nodiscard]] bool ClipRow(int32 Z, const FBox& FootprintBounds);

	void MarkSurfaceRow(int32 Z, const FBox& FootprintBounds, const FCustomNavSnapshotVolume& Volume,
		const FCustomNavVolumeMarkRange& Range);

	/** Point of cell (X, Z) inside the footprint where the column is measured, in grid units. False if there is none. */
	[[nodiscard]] bool FindSamplePoint(
		int32 X, int32 Z, const FDoubleInterval& CoveredRange, bool bCoverPartialCells, FVector2D& OutPoint);

	/** Span range of the solid in the column at GridPoint. False when the widened range is empty. */
	[[nodiscard]] bool FindColumnRange(const FCustomNavSnapshotVolume& Volume, const FCustomNavVolumeMarkRange& Range,
		const FVector2D& GridPoint, FInt32Interval& OutRange) const;

	[[nodiscard]] static bool IsInsideConvex(const TArray<FVector>& Polygon, const FVector2D& Point);

	[[nodiscard]] static FVector2D ComputeCentroid(const TArray<FVector>& Polygon);

	[[nodiscard]] static float EvaluateSurface(const FVector3f& Surface, float X, float Z);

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
