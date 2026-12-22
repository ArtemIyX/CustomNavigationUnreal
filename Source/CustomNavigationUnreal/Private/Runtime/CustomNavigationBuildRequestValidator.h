// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Build/CustomNavigationTileGrid.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"

struct FCustomNavDiagnostics;
struct FCustomNavRegionBuildRequest;
struct FCustomNavRegionUpdateRequest;
struct FCustomNavTileGeometry;
struct FCustomNavTileResidencyRequest;
struct FCustomNavTileAdmission;
struct FCustomNavTileContribution;
struct FCustomNavTileGeometryRequest;
struct FCustomNavTileKey;

/**
 * Checks of a region submission that need no runtime state, so they run on the caller's thread without the lock. The
 * content of the geometry is checked later by the builder: reading every vertex is too slow for a submission. Declared
 * tile geometry is the exception: its extent decides which tiles the submission concerns.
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
	/** Checks of a tile residency request that need neither its region nor its grid. */
	[[nodiscard]] static bool ValidateResidency(
		const FCustomNavTileResidencyRequest& Request, FCustomNavDiagnostics& Diagnostics);
	/** Every coordinate the request names must be a tile of Grid. */
	[[nodiscard]] static bool ValidateTileCoords(const FCustomNavTileResidencyRequest& Request,
		const FCustomNavTileGrid& Grid, FCustomNavDiagnostics& Diagnostics);
	/** The tile itself is checked against the region grid under the lock. */
	[[nodiscard]] static bool ValidateTile(const FCustomNavTileAdmission& Request, FCustomNavDiagnostics& Diagnostics);

	// Declared tile geometry, CustomNavigationBuildRequestValidatorGeometry.cpp
	[[nodiscard]] static bool ValidateGeometryRequest(
		const FCustomNavTileGeometryRequest& Request, FCustomNavDiagnostics& Diagnostics);
	/** Reads every vertex and fills the bounds of the contribution. Fails when the geometry has no finite extent. */
	[[nodiscard]] static bool MeasureGeometry(const TArray<FCustomNavGeometryChunkPtr>& Geometry,
		FCustomNavTileContribution& OutContribution, FCustomNavDiagnostics& Diagnostics);

private:
	[[nodiscard]] static bool ValidateTileKey(const FCustomNavTileKey& Key, FCustomNavDiagnostics& Diagnostics);
	// Tile residency, CustomNavigationBuildRequestValidatorResidency.cpp
	/** Null chunks and coordinates set twice. @param OutCoords The coordinates that are set. */
	[[nodiscard]] static bool ValidateTileGeometry(const TArray<FCustomNavTileGeometry>& SetGeometry,
		TArray<FIntPoint>& OutCoords, FCustomNavDiagnostics& Diagnostics);
	/** Finds a coordinate that is in both arrays. */
	[[nodiscard]] static bool FindSharedCoord(
		const TArray<FIntPoint>& First, const TArray<FIntPoint>& Second, FIntPoint& OutCoord);
	[[nodiscard]] static bool ValidateTileCoords(
		const TArray<FIntPoint>& Coords, const FCustomNavTileGrid& Grid, FCustomNavDiagnostics& Diagnostics);

	[[nodiscard]] static bool ValidateGeometry(
		const TArray<FCustomNavGeometryChunkPtr>& Geometry, FCustomNavDiagnostics& Diagnostics);
	[[nodiscard]] static bool ValidateDirtyBounds(const TArray<FBox>& DirtyBounds, FCustomNavDiagnostics& Diagnostics);
	/** An inverted box overlaps no tile, so accepting it would drop the change it stands for. A flat box is fine. */
	[[nodiscard]] static bool IsUsableBox(const FBox& Box);
};
