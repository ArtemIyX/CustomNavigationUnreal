// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Build/CustomNavigationTileGrid.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"

struct FCustomNavDiagnostics;
struct FCustomNavRegionBuildRequest;
struct FCustomNavRegionUpdateRequest;

/**
 * Checks of a region submission that need no runtime state, so they run on the caller's thread without the lock. The
 * content of the geometry is checked later by the builder: reading every vertex is too slow for a submission.
 */
class FCustomNavBuildRequestValidator
{
public:
	/** Stage name of submission diagnostics. */
	static const FName StageName;

	/** @param OutGrid Tile grid of the region; valid when the request is. */
	[[nodiscard]] static bool ValidateRegion(
		const FCustomNavRegionBuildRequest& Request, FCustomNavTileGrid& OutGrid, FCustomNavDiagnostics& Diagnostics);
	[[nodiscard]] static bool ValidateUpdate(
		const FCustomNavRegionUpdateRequest& Request, FCustomNavDiagnostics& Diagnostics);

private:
	[[nodiscard]] static bool ValidateGeometry(
		const TArray<FCustomNavGeometryChunkPtr>& Geometry, FCustomNavDiagnostics& Diagnostics);
	[[nodiscard]] static bool ValidateDirtyBounds(const TArray<FBox>& DirtyBounds, FCustomNavDiagnostics& Diagnostics);
	/** An inverted box overlaps no tile, so accepting it would drop the change it stands for. A flat box is fine. */
	[[nodiscard]] static bool IsUsableBox(const FBox& Box);
};
