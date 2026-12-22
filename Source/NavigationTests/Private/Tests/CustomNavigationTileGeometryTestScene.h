// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationBuildStatus.h"
#include "Data/Enums/CustomNavigationTileGeometryState.h"
#include "Data/Enums/CustomNavigationTileQueryState.h"
#include "Data/Struct/CustomNavigationRegionBuildRequest.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"
#include "Data/Struct/CustomNavigationTileGeometryRequest.h"
#include "Data/Struct/CustomNavigationTileLoadRequest.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

class FCustomNavRuntime;
class FCustomNavRuntimeTestEnv;
struct FCustomNavTileCompletion;

/**
 * Requests for streaming regions whose tiles read declared geometry. The region is the row of three tiles of
 * FCustomNavResidencyTestScene around the world origin, so West needs the input of West and Middle but not of East.
 */
class FCustomNavTileGeometryTestScene
{
public:
	/** Expected input revision of a coordinate nobody declared yet. */
	static constexpr uint64 Undeclared = 0;

	[[nodiscard]] static FVector GetOrigin();
	/** The row with every tile unloaded and no declared geometry. */
	[[nodiscard]] static FCustomNavRegionBuildRequest MakeRegion(const FCustomNavRegionKey& Key);
	[[nodiscard]] static FCustomNavTileKey MakeKey(
		const FCustomNavRuntime& Runtime, const FCustomNavRegionKey& Key, const FIntPoint& Coord);
	/** A load that reads the declared geometry. */
	[[nodiscard]] static FCustomNavTileLoadRequest MakeLoad(const FCustomNavTileKey& Key);
	/** Declares a floor over the core of the tile. */
	[[nodiscard]] static FCustomNavTileGeometryRequest MakeFloor(
		const FCustomNavTileKey& Key, uint64 ExpectedInputRevision);
	[[nodiscard]] static FCustomNavTileGeometryRequest MakeEmpty(
		const FCustomNavTileKey& Key, uint64 ExpectedInputRevision);
	[[nodiscard]] static FCustomNavTileGeometryRequest MakeWithdrawal(
		const FCustomNavTileKey& Key, uint64 ExpectedInputRevision);

	/** Submits the request, waits for a result with this status and returns the new input revision. */
	static uint64 Apply(const FCustomNavRuntimeTestEnv& Env, const FString& What,
		const FCustomNavTileGeometryRequest& Request, ECustomNavBuildStatus Expected);
	/** Declares the floors of West and Middle of an empty row and loads West. Returns false after a failure. */
	[[nodiscard]] static bool LoadPaddedWest(const FCustomNavRuntimeTestEnv& Env, const FCustomNavRegionKey& Key);
	/** Declares the floor of a loaded tile again and returns once its bake is held, so the request waits. */
	[[nodiscard]] static FCustomNavRequestHandle HoldChange(
		const FCustomNavRuntimeTestEnv& Env, const FCustomNavTileKey& Key);
	/** Expects the tile to be queryable like this and its own coordinate to have this geometry. */
	static void TestState(FAutomationTestBase& Test, const FCustomNavRuntime& Runtime, const FCustomNavTileKey& Key,
		ECustomNavTileQueryState Query, ECustomNavTileGeometryState Geometry);
	/** Expects the coordinates a loaded tile waits for. */
	static void TestMissing(FAutomationTestBase& Test, const FCustomNavRuntime& Runtime, const FCustomNavTileKey& Key,
		const TArray<FIntPoint>& Expected);
	[[nodiscard]] static uint64 GetInputRevision(const FCustomNavRuntime& Runtime, const FCustomNavTileKey& Key);
};

#endif
