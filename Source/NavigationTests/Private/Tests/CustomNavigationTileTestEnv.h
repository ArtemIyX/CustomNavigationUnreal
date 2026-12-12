// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Data/CustomNavigationTypes.h"
#include "Tests/CustomNavigationPathTestEnv.h"

#if WITH_DEV_AUTOMATION_TESTS

class FCustomNavHardcodedGeometryProvider;
class UCustomNavigationWorldSubsystem;
struct FCustomNavTileBuildTimes;

/**
 * Test world for tiled regions: a 2 x 2 grid of 1200 cm tiles around a chosen centre. Wraps the path test world, so
 * builds run only when the test runs the queued jobs, the clock is frozen and one hardcoded provider is registered.
 * Tile (0, 0) is at the region's minimum X and Y; the X seam runs along Center.X and the Y seam along Center.Y.
 */
class FCustomNavTileTestEnv
{
public:
	static constexpr EAutomationTestFlags Flags = FCustomNavPathTestEnv::Flags;
	static constexpr float CellSize = 20.f;
	static constexpr int32 TileSizeCells = 60;
	/** TileSizeCells * CellSize [cm]. */
	static constexpr double TileSize = 1200.0;
	static constexpr int32 TilesPerAxis = 2;
	static constexpr int32 NumTiles = TilesPerAxis * TilesPerAxis;
	/** Default AgentRadius over CellSize, rounded up, plus Recast's 3 cells of padding [cm]. */
	static constexpr double BorderSize = 100.0;
	static constexpr double RegionMinZ = -100.0;
	static constexpr double RegionMaxZ = 600.0;
	/** Height of obstacle boxes; far above MaxClimb, so the agent walks around them [cm]. */
	static constexpr double ObstacleHeight = 300.0;
	/** Safety limit for BuildUntilIdle; every pass bakes at most one tile. */
	static constexpr int32 MaxSchedulerPasses = 64;
	/** Tile vertices lie on cells aligned with the tile edges; this only absorbs float rounding [cm]. */
	static constexpr double CoreTolerance = 1.0;

	explicit FCustomNavTileTestEnv(FAutomationTestBase& InTest);

	FCustomNavTileTestEnv(const FCustomNavTileTestEnv&) = delete;
	FCustomNavTileTestEnv& operator=(const FCustomNavTileTestEnv&) = delete;

	[[nodiscard]] bool Init();

	[[nodiscard]] UCustomNavigationWorldSubsystem& GetSubsystem() const;
	[[nodiscard]] FCustomNavHardcodedGeometryProvider& GetProvider() const;
	[[nodiscard]] UWorld* GetWorld() const;

	/** Requests the 2 x 2 region around Center without building it. Returns the desired revision, 0 if refused. */
	uint64 RequestRegion(const FCustomNavRegionKey& Key, const FVector& Center, bool bTiled = true) const;
	/** Requests the region around Center and builds until it is published. Reports failures to the test. */
	[[nodiscard]] FCustomNavRegionMeshPtr BuildRegion(
		const FCustomNavRegionKey& Key, const FVector& Center, bool bTiled = true) const;
	/** Same for a region with its own bounds or settings. */
	[[nodiscard]] FCustomNavRegionMeshPtr BuildRegion(const FCustomNavRegionRequest& Request) const;
	/** Launches due builds, runs them and publishes their results until nothing is pending or running. */
	FCustomNavTileBuildTimes BuildUntilIdle() const;
	/** One scheduler pass: collects and launches at most one tile. */
	void Flush() const;
	/** Runs the launched job and applies its result on the game thread. */
	void RunJobs() const;

	/** Adds a square floor plane centred on Center. */
	void AddFloor(const FVector& Center, double HalfSize) const;
	/** Adds an obstacle box standing on the floor around Center and returns its bounds. */
	FBox AddObstacle(const FVector& Center, const FVector2D& HalfExtent) const;

	[[nodiscard]] static FCustomNavBuildSettings MakeSettings(bool bTiled);
	[[nodiscard]] static FCustomNavRegionRequest MakeRegionRequest(
		const FCustomNavRegionKey& Key, const FVector& Center, bool bTiled);
	[[nodiscard]] static FBox MakeRegionBounds(const FVector& Center);
	/** Core bounds of a tile of the region around Center. */
	[[nodiscard]] static FBox GetTileBounds(const FVector& Center, const FIntPoint& Coord);
	/** Centre of a tile at the height of Center. */
	[[nodiscard]] static FVector GetTileCenter(const FVector& Center, const FIntPoint& Coord);
	/** Index of a tile in FCustomNavRegionMesh::Tiles. */
	[[nodiscard]] static int32 GetTileIndex(const FIntPoint& Coord);
	/** An obstacle extended below the floor, so DoesRouteCross also catches segments at floor height. */
	[[nodiscard]] static FBox MakeRouteCheck(const FBox& Obstacle);

	/** Expects exactly these tiles to wait for a rebuild, in grid order. */
	void TestDirtyTiles(const FString& What, const FCustomNavRegionKey& Key, const TArray<FIntPoint>& Expected) const;
	/** Expects exactly these tiles to have been baked for Mesh; the others were reinstalled from cached data. */
	void TestRebuiltTiles(
		const FString& What, const FCustomNavRegionMesh& Mesh, const TArray<FIntPoint>& Expected) const;
	/** Expects one entry per tile in grid order, each tile's polygons inside its core bounds. */
	void TestTileLayout(const FString& What, const FCustomNavRegionMesh& Mesh, const FVector& Center) const;
	/** Expects complete routes from Start to Goal and back, both on the current published revision. */
	void TestRouteBothWays(
		const FString& What, const FCustomNavRegionKey& Key, const FVector& Start, const FVector& Goal) const;
	/** Expects FCustomNavTileGrid::Make to refuse the region with an InvalidTileGrid error. */
	static void TestGridRejected(FAutomationTestBase& Test, const FString& What, const FBox& RegionBounds,
		const FCustomNavBuildSettings& Settings);

private:
	static constexpr double MillisecondsPerSecond = 1000.0;

	[[nodiscard]] bool HasBuildWork() const;
	void TestRoute(
		const FString& What, const FCustomNavRegionKey& Key, const FVector& Start, const FVector& Goal) const;
	/** Vertices of polygons [FirstPoly, FirstPoly + NumPolys) outside Bounds horizontally. */
	[[nodiscard]] static int32 CountVerticesOutside(
		const FCustomNavRegionMesh& Mesh, int32 FirstPoly, int32 NumPolys, const FBox& Bounds);

	FAutomationTestBase& Test;
	FCustomNavPathTestEnv PathEnv;
};

#endif
