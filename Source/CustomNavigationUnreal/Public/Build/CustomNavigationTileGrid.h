// Created by Stalker7274

#pragma once

/**
 * INTERNAL: exported only for automation tests. Not a stable API.
 * Contains no Recast types.
 */

#include "CoreMinimal.h"

struct FCustomNavBuildSettings;
struct FCustomNavDiagnostics;
struct FCustomNavSnapshotFrame;
struct FCustomNavSnapshotTile;

/**
 * Horizontal tile grid of one tiled region. Tile (0, 0) sits at the region's minimum X and Y; X maps to Detour's tileX
 * and Y to tileY. Coordinates are relative to the region, so a tile keeps them when the world origin moves.
 *
 * Each tile has two footprints. The core bounds are its output. The input bounds add BorderCells on every horizontal
 * side: Recast needs that much context to erode and trace contours at a seam exactly as the neighbouring tile does.
 */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavTileGrid
{
public:
	static constexpr int32 MinTileSizeCells = 16;
	static constexpr int32 MaxTileSizeCells = 4096;
	static constexpr int32 MaxTiles = 256;
	/** Recast's tiled pipeline pads the erosion radius by 3 cells so contours at a seam see the same cells on both sides. */
	static constexpr int32 BorderPaddingCells = 3;
	/**
	 * Largest horizontal extent of a tiled region [cm]. Detour joins two tiles only where their seam vertices agree within
	 * 0.01 units. Vertices are floats relative to the region centre, and past +-32768 their rounding nears that tolerance.
	 */
	static constexpr double MaxRegionExtent = 65536.0;
	/** How far the region may be from a whole number of tiles, in cells, and still count as aligned (float input). */
	static constexpr double AlignmentToleranceCells = 1e-3;
	/** Stage name of grid validation diagnostics. */
	static const FName StageName;

	/** Derives the grid of RegionBounds. On failure adds InvalidTileGrid errors and returns an invalid grid. */
	[[nodiscard]] static FCustomNavTileGrid Make(
		const FBox& RegionBounds, const FCustomNavBuildSettings& Settings, FCustomNavDiagnostics& Diagnostics);

	bool IsValid() const { return TilesX > 0 && TilesY > 0; }
	int32 NumTilesX() const { return TilesX; }
	int32 NumTilesY() const { return TilesY; }
	int32 NumTiles() const { return TilesX * TilesY; }
	int32 GetBorderCells() const { return BorderCells; }
	/** Detour polygon capacity of one tile: 32-bit polygon references share their bits between tile and polygon index. */
	int32 GetMaxPolysPerTile() const { return MaxPolysPerTile; }
	double GetTileWorldSize() const { return TileWorldSize; }
	const FBox& GetRegionBounds() const { return RegionBounds; }

	[[nodiscard]] bool Contains(const FIntPoint& Coord) const;
	/** Row-major index (Y, then X): the stable order of tiles in builds, assembly and output. */
	[[nodiscard]] int32 GetTileIndex(const FIntPoint& Coord) const;
	[[nodiscard]] FIntPoint GetTileCoord(int32 Index) const;
	/**
	 * Tile whose core owns the point, from its X and Y alone. Cores are half-open: a seam belongs to the tile on its
	 * positive side and the outer maximum edges to no tile. A component outside the grid is INDEX_NONE and never clamped,
	 * so Contains tells whether a tile was found; both are INDEX_NONE for a point that is not finite.
	 */
	[[nodiscard]] FIntPoint FindTileAt(const FVector& Point) const;
	[[nodiscard]] FBox GetCoreBounds(const FIntPoint& Coord) const;
	[[nodiscard]] FBox GetInputBounds(const FIntPoint& Coord) const;
	/**
	 * Geometry kept for a tile: its input bounds plus the clip slack of a single-region build, cut to the region's own clip
	 * bounds. Geometry past the region's navigation boundary never reaches a tile, while the raster grid stays padded.
	 */
	[[nodiscard]] FBox GetClipBounds(const FIntPoint& Coord) const;
	/** Tiles whose input bounds intersect Bounds, in stable order. */
	[[nodiscard]] TArray<FIntPoint> FindTilesOverlapping(const FBox& Bounds) const;
	/** Replaces OutTiles with tiles whose clip bounds intersect Bounds, in stable order. */
	void FindTilesWithClippedGeometry(const FBox& Bounds, TArray<FIntPoint>& OutTiles) const;
	/** Counts matches and emits coordinates only when that count fits in MaxToEmit. */
	[[nodiscard]] int32 FindTilesWithClippedGeometry(
		const FBox& Bounds, int32 MaxToEmit, TArray<FIntPoint>& OutTiles) const;
	/**
	 * Replaces OutTiles with the tiles whose core the clip bounds of Coord reach, Coord included, in stable order: the
	 * coordinates whose geometry the tile reads.
	 */
	void FindInputTiles(const FIntPoint& Coord, TArray<FIntPoint>& OutTiles) const;
	/** True if Bounds reaches geometry a tile keeps: the region plus the clip slack its outer tiles rasterize. */
	[[nodiscard]] bool IsAffectedBy(const FBox& Bounds) const;
	[[nodiscard]] TArray<FIntPoint> GetAllTiles() const;
	/** Placement of the tile's snapshot: the region centre as origin, the core as output, the input bounds as voxel grid. */
	[[nodiscard]] FCustomNavSnapshotFrame MakeSnapshotFrame(const FIntPoint& Coord) const;
	/** Tile part of the tile's snapshot, in the frame of MakeSnapshotFrame. */
	[[nodiscard]] FCustomNavSnapshotTile MakeSnapshotTile(const FIntPoint& Coord) const;

private:
	/**
	 * Detour polygon references are 32 bits split into salt, tile and polygon index, and dtNavMesh::init rejects fewer
	 * than 10 salt bits: tile and polygon index share the remaining 22.
	 */
	static constexpr int32 PolyRefIndexBits = 22;
	/** World-space rounding budget [cm], leaving room for float conversion under Detour's 0.01 cm seam tolerance. */
	static constexpr double MaxWorldAlignmentError = 0.001;

	[[nodiscard]] static bool ValidateTileSize(
		const FCustomNavBuildSettings& Settings, FCustomNavDiagnostics& Diagnostics);
	[[nodiscard]] static bool ValidateRegion(const FBox& RegionBounds, FCustomNavDiagnostics& Diagnostics);
	/** Whole tiles along one axis, or 0 (with an error) when the size is not a whole number of tiles. */
	[[nodiscard]] int32 CountTiles(double Size, const TCHAR* AxisName, FCustomNavDiagnostics& Diagnostics) const;
	[[nodiscard]] bool ValidateCapacity(const FCustomNavBuildSettings& Settings, FCustomNavDiagnostics& Diagnostics);
	/** Shared edge of adjacent cores, including the region's outer maximum. */
	[[nodiscard]] double GetCoreEdge(int32 Axis, int32 Index) const;
	[[nodiscard]] bool ValidateAxisPrecision(int32 Axis, FCustomNavDiagnostics& Diagnostics) const;
	[[nodiscard]] bool IsAlignedDistance(double Distance, double Expected) const;
	/** Tile index of Value on that axis, or INDEX_NONE outside the grid. */
	[[nodiscard]] int32 FindAxisTile(double Value, int32 Axis) const;
	/** Finds the first tile whose clipped max reaches a lower bound, or whose clipped min exceeds an upper bound. */
	[[nodiscard]] int32 FindClippedAxisLimit(double Bound, int32 Axis, bool bIsUpperBound) const;
	[[nodiscard]] static FBox ExpandHorizontally(const FBox& Box, double Distance);

	FBox RegionBounds = FBox(ForceInit);
	FBox RegionClipBounds = FBox(ForceInit);
	double TileWorldSize = 0.0;
	double CellSize = 0.0;
	double ClipMargin = 0.0;
	int32 TilesX = 0;
	int32 TilesY = 0;
	int32 BorderCells = 0;
	int32 MaxPolysPerTile = 0;
};
