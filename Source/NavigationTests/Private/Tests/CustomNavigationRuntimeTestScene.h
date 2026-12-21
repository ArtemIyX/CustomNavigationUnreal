// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Containers/StaticArray.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"
#include "Data/Struct/CustomNavigationPathSubmission.h"
#include "Data/Struct/CustomNavigationRegionBuildRequest.h"
#include "Data/Struct/CustomNavigationRegionUpdateRequest.h"
#include <atomic>

#if WITH_DEV_AUTOMATION_TESTS

/**
 * Synthetic input for runtime tests, made without a world or a provider. Regions are the 2 x 2 tiles of
 * FCustomNavTileTestEnv around a centre.
 */
class FCustomNavRuntimeTestScene
{
public:
	using FGeometry = TArray<FCustomNavGeometryChunkPtr>;

	/** Half size of the obstacles most tests use [cm]. */
	static constexpr double ObstacleHalfSize = 100.0;

	/** One floor rectangle per tile, so a rebuild reads only what is near its tile. */
	[[nodiscard]] static FGeometry MakeFloor(const FVector& Center);
	/** Bounds of an obstacle that stands on the floor around Center. */
	[[nodiscard]] static FBox MakeObstacleBounds(const FVector& Center);
	/** An obstacle in the way of MakeCrossTilePath, far enough from the seams to change tile (0, 0) only. */
	[[nodiscard]] static FBox MakeRouteObstacle(const FVector& Center);
	[[nodiscard]] static FCustomNavGeometryChunkPtr MakeBox(const FBox& Box);
	/** Only the upper side of the box, facing up: a floor without walls at its edges. */
	[[nodiscard]] static FCustomNavGeometryChunkPtr MakePlane(const FBox& Box);
	/**
	 * A box with enough vertices for the runtime to remember its bounds. Allocated apart from its reference count, so the
	 * next chunk can get the address of one that was freed although the runtime still points to it weakly.
	 */
	[[nodiscard]] static FCustomNavGeometryChunkPtr MakeLargeBox(const FBox& Box);
	/** A box with an index that points past its vertices, so baking a tile it touches fails. */
	[[nodiscard]] static FCustomNavGeometryChunkPtr MakeBrokenBox(const FBox& Box);

	[[nodiscard]] static FCustomNavRegionBuildRequest MakeRegion(
		const FCustomNavRegionKey& Key, const FVector& Center, const FGeometry& Geometry);
	/** The floor without obstacles. */
	[[nodiscard]] static FCustomNavRegionBuildRequest MakeFloorRegion(
		const FCustomNavRegionKey& Key, const FVector& Center);
	[[nodiscard]] static FCustomNavRegionUpdateRequest MakeUpdate(
		const FCustomNavRegionKey& Key, const FGeometry& Geometry, const FBox& DirtyBounds);
	/** A query from the lower left to the upper right tile, so its route crosses both seams. */
	[[nodiscard]] static FCustomNavPathSubmission MakeCrossTilePath(
		const FCustomNavRegionKey& Key, const FVector& Center);

private:
	static constexpr uint32 CornersPerQuad = 4;
	/** Equal slices a large box is put together from. */
	static constexpr int32 NumLargeBoxSlices = 8;
	using FQuad = TStaticArray<FVector, CornersPerQuad>;

	[[nodiscard]] static TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> MakeChunk();
	static void SetSource(FCustomNavGeometryChunk& Chunk);
	static void AddQuad(FCustomNavGeometryChunk& Chunk, const FQuad& Corners);
	/** The upper side of the box, facing up. */
	static void AddTop(FCustomNavGeometryChunk& Chunk, const FBox& Box);
	static void AddWalls(FCustomNavGeometryChunk& Chunk, const FBox& Box);

	/** Unique ids, so chunks of different shapes never claim to be the same source. */
	static std::atomic<uint64> LastObjectId;
};

#endif
