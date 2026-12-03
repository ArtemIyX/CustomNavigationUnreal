// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

namespace CustomNavRecast
{
	struct rcCompactHeightfield;
}

struct FCustomNavSnapshotVolume;

/**
 * Removes the spans of a solid-top volume from every cell its footprint overlaps with positive area. Recast's
 * rcMarkConvexPolyArea tests only cell centres, while the rasterized top covers every cell the box touches, so a strip
 * thinner than a cell (or one centred on a cell boundary) would keep a walkable top there. Cells that only share an
 * edge or a corner with the footprint stay untouched.
 */
class FCustomNavSolidTopMarker
{
public:
	/** Marks spans whose bottom lies within [MinY, MaxY] (Recast space) as null area. */
	static void Mark(const FCustomNavSnapshotVolume& Volume, float MinY, float MaxY, CustomNavRecast::rcCompactHeightfield& Chf);

private:
	[[nodiscard]] static double ComputeOverlapArea(const TArray<FVector>& Footprint, const FBox& Cell);
	static void MarkColumn(int32 X, int32 Z, int32 MinSpanY, int32 MaxSpanY, CustomNavRecast::rcCompactHeightfield& Chf);
};
