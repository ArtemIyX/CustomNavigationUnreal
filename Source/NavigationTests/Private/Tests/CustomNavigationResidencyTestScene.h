// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationPathSubmission.h"
#include "Data/Struct/CustomNavigationRegionBuildRequest.h"
#include "Data/Struct/CustomNavigationTileResidencyRequest.h"
#include "Tests/CustomNavigationTileTestEnv.h"

#if WITH_DEV_AUTOMATION_TESTS

class FCustomNavRuntime;
class FCustomNavRuntimeTestEnv;
struct FCustomNavBuildCompletion;

/**
 * Synthetic input for caller-driven regions. A grid is placed by its minimum corner Origin, whose Z is the floor height;
 * tiles have the size of FCustomNavTileTestEnv. Most tests use a row of three tiles, West, Middle and East, so West and
 * East each read the Middle coordinate as padding but not each other.
 */
class FCustomNavResidencyTestScene
{
public:
	using FCoords = TArray<FIntPoint>;

	static constexpr double TileSize = FCustomNavTileTestEnv::TileSize;
	static constexpr int32 RowTiles = 3;
	static const FIntPoint RowSize;
	static const FIntPoint West;
	static const FIntPoint Middle;
	static const FIntPoint East;

	/** Origin of the row whose middle tile is centred on Center. */
	[[nodiscard]] static FVector MakeRowOrigin(const FVector& Center);
	/** A caller-driven region of GridSize tiles without geometry. */
	[[nodiscard]] static FCustomNavRegionBuildRequest MakeRegion(
		const FCustomNavRegionKey& Key, const FVector& Origin, const FIntPoint& GridSize);
	/** Core bounds of a tile, between the region's lowest and highest Z. */
	[[nodiscard]] static FBox GetTileBounds(const FVector& Origin, const FIntPoint& Coord);
	/** Centre of a tile at floor height. */
	[[nodiscard]] static FVector GetTileCenter(const FVector& Origin, const FIntPoint& Coord);
	/** X of the seam between a tile and the next one along X. */
	[[nodiscard]] static double GetSeamX(const FVector& Origin, const FIntPoint& Coord);

	/** A floor over the core of the coordinate. */
	[[nodiscard]] static FCustomNavTileGeometry MakeFloor(const FVector& Origin, const FIntPoint& Coord);
	/** Input of a coordinate that is known to hold nothing. */
	[[nodiscard]] static FCustomNavTileGeometry MakeEmpty(const FIntPoint& Coord);
	[[nodiscard]] static FCustomNavTileResidencyRequest MakeRequest(const FCustomNavRegionKey& Key);
	/** Sets the floor of every coordinate in Floors and loads the tiles in Loads. */
	[[nodiscard]] static FCustomNavTileResidencyRequest MakeLoad(
		const FCustomNavRegionKey& Key, const FVector& Origin, const FCoords& Floors, const FCoords& Loads);
	[[nodiscard]] static FCustomNavTileResidencyRequest MakeUnload(
		const FCustomNavRegionKey& Key, const FCoords& Tiles);
	[[nodiscard]] static FCustomNavPathSubmission MakePath(
		const FCustomNavRegionKey& Key, const FVector& Start, const FVector& Goal);

	/** Submits the change, waits for its build and expects Expected. */
	static FCustomNavBuildCompletion Apply(const FCustomNavRuntimeTestEnv& Env, const FString& What,
		const FCustomNavTileResidencyRequest& Request, ECustomNavBuildStatus Expected);
	/** Expects the mesh to hold exactly these tiles, in grid order. */
	static void TestTiles(
		FAutomationTestBase& Test, const FString& What, const FCustomNavRegionMeshPtr& Mesh, const FCoords& Expected);
	/** Expects equal polygons and detail meshes: the same tiles baked from the same input. */
	static void TestSameMesh(FAutomationTestBase& Test, const FString& What, const FCustomNavRegionMeshPtr& Actual,
		const FCustomNavRegionMeshPtr& Expected);
	/**
	 * Polls until no replaced mesh is held any more. A query worker drops its snapshot just after it stores the result,
	 * so the result alone does not mean the snapshot is gone. Returns false after a timeout.
	 */
	[[nodiscard]] static bool WaitForRetainedMeshes(const FCustomNavRuntime& Runtime);

private:
	static constexpr double TimeoutSeconds = 60.0;
	static constexpr float PollSeconds = 0.001f;
};

#endif
