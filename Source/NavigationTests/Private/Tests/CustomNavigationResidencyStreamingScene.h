// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationTileResidencyRequest.h"
#include "Tests/CustomNavigationResidencyTestScene.h"

#if WITH_DEV_AUTOMATION_TESTS

class FAutomationTestBase;
struct FCustomNavRegionMesh;
struct FCustomNavRuntimeStats;

/**
 * A window of WindowColumns tile columns that moves along X over a GridSize grid, one column per request, as a streaming
 * game would load the tiles around a player. The input ring is one column wider on each side, because a tile reads its
 * neighbours' input.
 */
class FCustomNavResidencyStreamingScene
{
public:
	using FCoords = FCustomNavResidencyTestScene::FCoords;

	static constexpr int32 GridColumns = 6;
	static constexpr int32 GridRows = 3;
	static constexpr int32 WindowColumns = 3;
	/** First column of the window's last position, at the end of the grid. */
	static constexpr int32 LastWindowColumn = GridColumns - WindowColumns;
	static const FIntPoint GridSize;

	/** Coordinates of the columns First to Last of the grid, in grid order; columns outside the grid are skipped. */
	[[nodiscard]] static FCoords GetColumns(int32 First, int32 Last);
	/** Loads the window that starts at column First, with every input it reads, in one request. */
	[[nodiscard]] static FCustomNavTileResidencyRequest MakeWindow(
		const FCustomNavRegionKey& Key, const FVector& Origin, int32 First);
	/** Moves the window from column First - 1 to column First: one column of tiles and of input enters, one leaves. */
	[[nodiscard]] static FCustomNavTileResidencyRequest MakeStep(
		const FCustomNavRegionKey& Key, const FVector& Origin, int32 First);
	/** Reports the bake, assembly, publication and memory figures of one step. */
	static void LogStep(FAutomationTestBase& Test, const FString& What, const FCustomNavRegionMesh& Mesh,
		const FCustomNavRuntimeStats& Stats, double LatencyMs);

private:
	static const FName AssemblyStage;
	static constexpr double BytesPerKiB = 1024.0;

	/** Sets the floor of every coordinate in Coords. */
	static void AddFloors(const FVector& Origin, const FCoords& Coords, FCustomNavTileResidencyRequest& Request);
};

#endif
