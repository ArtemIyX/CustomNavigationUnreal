// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationRegionBuildRequest.h"
#include "Data/Struct/CustomNavigationTileKey.h"
#include "Data/Struct/CustomNavigationTileLoadRequest.h"
#include "Data/Struct/CustomNavigationTileUnloadRequest.h"
#include "Data/Struct/CustomNavigationTileUpdateRequest.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"

#if WITH_DEV_AUTOMATION_TESTS

class FCustomNavRuntime;

/** Tile requests for streaming regions on the 2 x 2 grid of FCustomNavRuntimeTestScene. */
class FCustomNavRuntimeTileScene
{
public:
	using FGeometry = FCustomNavRuntimeTestScene::FGeometry;

	/** Input revision most tests load their tiles with. */
	static constexpr uint64 FirstInput = 1;

	/** The grid of FCustomNavRuntimeTestScene::MakeFloorRegion with every tile unloaded. */
	[[nodiscard]] static FCustomNavRegionBuildRequest MakeStreamingRegion(
		const FCustomNavRegionKey& Key, const FVector& Center);
	[[nodiscard]] static FCustomNavTileKey MakeKey(
		const FCustomNavRuntime& Runtime, const FCustomNavRegionBuildRequest& Region, const FIntPoint& Coord);
	/** Coordinates of the grid in grid order. */
	[[nodiscard]] static TArray<FIntPoint> GetCoords();
	[[nodiscard]] static FCustomNavTileLoadRequest MakeLoad(
		const FCustomNavTileKey& Key, uint64 InputRevision, const FGeometry& Geometry);
	/** Gives the loaded tile of Load.Key the input of Load. */
	[[nodiscard]] static FCustomNavTileUpdateRequest MakeUpdate(
		const FCustomNavTileLoadRequest& Load, uint64 Generation);
	[[nodiscard]] static FCustomNavTileUnloadRequest MakeUnload(const FCustomNavTileKey& Key, uint64 Generation);
};

#endif
