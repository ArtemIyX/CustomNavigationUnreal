// Created by Stalker7274

#pragma once

/**
 * INTERNAL: exported only for automation tests. Not a stable API.
 * Contains no Recast types.
 */

#include "Data/CustomNavigationTypes.h"
#include "Data/Struct/CustomNavigationBuildSnapshot.h"
#include "Data/Struct/CustomNavigationSnapshotFrame.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"

struct FCustomNavCancellation;

namespace CustomNavigation
{
	/** UE world -> Recast local (see FCustomNavBuildSnapshot). */
	CUSTOMNAVIGATIONUNREAL_API FVector3f WorldToRecast(const FVector& World, const FVector& Origin);
	/** Recast local -> UE world. */
	CUSTOMNAVIGATIONUNREAL_API FVector RecastToWorld(const FVector3f& Recast, const FVector& Origin);
	CUSTOMNAVIGATIONUNREAL_API FVector RecastToWorld(float X, float Y, float Z, const FVector& Origin);

	/** Voxel grid size the build would use, or false if bounds/settings are unusable. */
	CUSTOMNAVIGATIONUNREAL_API bool ComputeGridSize(const FBox& WorldBounds, const FCustomNavBuildSettings& Settings, int64& OutWidth, int64& OutDepth, int64& OutHeightCells);

	/** Checks the vertical raster extent against Recast's span height limit without narrowing it first. */
	CUSTOMNAVIGATIONUNREAL_API bool ValidateSnapshotHeight(
		const FBox& RasterBounds, const FCustomNavBuildSettings& Settings, FCustomNavDiagnostics& Diagnostics);

	/** Validates settings alone. Returns false and adds InvalidSettings errors. */
	CUSTOMNAVIGATIONUNREAL_API bool ValidateSettings(const FCustomNavBuildSettings& Settings, FCustomNavDiagnostics& Diagnostics);

	/**
	 * Validates collected chunks and freezes them into a snapshot. Touches only its arguments, so any thread may call it.
	 *
	 * Rejects (returns InvalidInput): bad bounds or settings, non-finite vertices, index count not a multiple of 3,
	 * out-of-range indices, wrong area count, area id > 63, too many vertices/triangles, too large grid, malformed solid volumes.
	 * Returns NoGeometry when nothing usable is left.
	 * Degenerate triangles (repeated index or ~zero area) are dropped with a Warning; Recast cannot use them anyway.
	 *
	 * @return ECustomNavBuildStatus::Success and a filled OutSnapshot, or the failure status.
	 */
	CUSTOMNAVIGATIONUNREAL_API ECustomNavBuildStatus BuildSnapshot(const FCustomNavBuildToken& Token,
	                                                               const FBox& WorldBounds,
	                                                               const FCustomNavBuildSettings& Settings,
	                                                               const TArray<FCustomNavGeometryChunk>& Chunks,
	                                                               FCustomNavBuildSnapshot& OutSnapshot,
	                                                               FCustomNavDiagnostics& Diagnostics);

	/**
	 * Same as above with an explicit frame: the grid covers Frame.RasterBounds and is validated as WorldBounds is above,
	 * geometry is clipped to Frame.ClipBounds, and coordinates are relative to Frame.Origin. Used for tiles.
	 * OutSnapshot.Tile is left empty; the caller fills it.
	 */
	CUSTOMNAVIGATIONUNREAL_API ECustomNavBuildStatus BuildSnapshot(const FCustomNavBuildToken& Token,
		const FCustomNavSnapshotFrame& Frame, const FCustomNavBuildSettings& Settings,
		const TArray<FCustomNavGeometryChunk>& Chunks, FCustomNavBuildSnapshot& OutSnapshot,
		FCustomNavDiagnostics& Diagnostics);

	/** Same for borrowed chunks. None may be null. Cancellation drops a partially filled snapshot. */
	CUSTOMNAVIGATIONUNREAL_API ECustomNavBuildStatus BuildSnapshotFromSources(const FCustomNavBuildToken& Token,
		const FCustomNavSnapshotFrame& Frame, const FCustomNavBuildSettings& Settings,
		TConstArrayView<const FCustomNavGeometryChunk*> Chunks, FCustomNavBuildSnapshot& OutSnapshot,
		FCustomNavDiagnostics& Diagnostics, const FCustomNavCancellation* Cancellation = nullptr);
}
