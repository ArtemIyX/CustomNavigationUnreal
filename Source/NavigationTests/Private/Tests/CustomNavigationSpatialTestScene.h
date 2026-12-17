// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"
#include "Data/Struct/CustomNavigationProjectionRequest.h"
#include "Data/Struct/CustomNavigationRaycastRequest.h"
#include "Data/Struct/CustomNavigationReachabilityRequest.h"
#include "Data/Struct/CustomNavigationRegionBuildRequest.h"
#include <atomic>

#if WITH_DEV_AUTOMATION_TESTS

/**
 * Regions and requests for the spatial query tests: the 2 x 2 tiles of FCustomNavTileTestEnv around a centre, made of
 * flat planes without a world or a provider.
 */
class FCustomNavSpatialTestScene
{
public:
	using FGeometry = TArray<FCustomNavGeometryChunkPtr>;
	using FAreaId = uint8;

	/** Area id of the strip in MakeStripRegion. */
	static constexpr FAreaId StripArea = 5;
	/** The strip runs along Y through both tiles of column 1, between these distances past the X seam [cm]. */
	static constexpr double StripMinOffset = 200.0;
	static constexpr double StripMaxOffset = 400.0;
	/** Height of the deck over tile (0, 0) in MakeStackedRegion above the floor [cm]. */
	static constexpr double DeckHeight = 300.0;
	/** Distance the deck keeps from the edges of its tile [cm]. */
	static constexpr double DeckInset = 200.0;
	/** Height of tile (1, 1) in MakeStepRegion above the others; far above MaxClimb, so no seam connects it [cm]. */
	static constexpr double StepHeight = 100.0;
	/** A navmesh surface is within this of the geometry: two cell heights [cm]. */
	static constexpr double HeightTolerance = 20.0;
	/** A boundary on the navmesh is within this of the geometry edge that makes it: two cells [cm]. */
	static constexpr double EdgeTolerance = 40.0;

	/** The floor of every tile, and a deck over tile (0, 0) that nothing connects to the floor. */
	[[nodiscard]] static FCustomNavRegionBuildRequest MakeStackedRegion(
		const FCustomNavRegionKey& Key, const FVector& Center);
	/** The floor of every tile, with the strip of StripArea running through the tiles of column 1. */
	[[nodiscard]] static FCustomNavRegionBuildRequest MakeStripRegion(
		const FCustomNavRegionKey& Key, const FVector& Center);
	/** The floor of every tile, with tile (1, 1) raised by StepHeight. */
	[[nodiscard]] static FCustomNavRegionBuildRequest MakeStepRegion(
		const FCustomNavRegionKey& Key, const FVector& Center);
	/**
	 * The floor of every tile but (0, 0), which holds only the triangle below its diagonal, so the navmesh there has edges
	 * along no axis.
	 */
	[[nodiscard]] static FCustomNavRegionBuildRequest MakeWedgeRegion(
		const FCustomNavRegionKey& Key, const FVector& Center);
	/** Centre of the triangle of MakeWedgeRegion. */
	[[nodiscard]] static FVector GetWedgeCenter(const FVector& Center);
	/** Point on the triangle's diagonal, Fraction of the way from its corner at maximum X to its corner at maximum Y. */
	[[nodiscard]] static FVector GetWedgeEdgePoint(const FVector& Center, double Fraction);

	[[nodiscard]] static FCustomNavProjectionRequest MakeProjection(
		const FCustomNavRegionKey& Key, const FVector& Point);
	[[nodiscard]] static FCustomNavRaycastRequest MakeRaycast(
		const FCustomNavRegionKey& Key, const FVector& Start, const FVector& End);
	[[nodiscard]] static FCustomNavReachabilityRequest MakeReachability(
		const FCustomNavRegionKey& Key, const FVector& Start, float MaxCost);
	/** Same request, starting on a polygon of an earlier result. */
	[[nodiscard]] static FCustomNavRaycastRequest WithStartPolygon(
		const FCustomNavRaycastRequest& Request, const FCustomNavPolygonRef& Polygon);
	[[nodiscard]] static FCustomNavReachabilityRequest WithStartPolygon(
		const FCustomNavReachabilityRequest& Request, const FCustomNavPolygonRef& Polygon);

	/** True when Location lies over the core of the tile, seen from above. */
	[[nodiscard]] static bool IsOverTile(const FVector& Center, const FIntPoint& Coord, const FVector& Location);

private:
	/** One floor chunk per tile, so the tiles stay apart as in FCustomNavRuntimeTestScene::MakeFloor. */
	[[nodiscard]] static FGeometry MakeTileFloors(const FVector& Center, const FIntPoint& RaisedTile, double RaisedBy);
	[[nodiscard]] static FCustomNavGeometryChunkPtr MakeStripTile(const FBox& Tile, double StripMinX, double StripMaxX);
	/** The upward facing triangle at Height over the corners of Tile at its minimum X, its minimum Y or both. */
	[[nodiscard]] static FCustomNavGeometryChunkPtr MakeWedgeTile(const FBox& Tile, double Height);
	[[nodiscard]] static TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> MakeChunk();
	/** An upward facing rectangle at Height over the X and Y extent of Rect. */
	static void AddPlane(FCustomNavGeometryChunk& Chunk, const FBox& Rect, double Height, FAreaId Area);

	static std::atomic<uint64> LastObjectId;
};

#endif
