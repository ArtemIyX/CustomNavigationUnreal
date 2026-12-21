// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationTileTarget.h"

/** What the submissions of a region since the builder's last turn changed for it. Later submissions merge into it. */
struct FCustomNavPendingInput
{
	/** Tiles touched by updates. */
	TSet<FIntPoint> DirtyTiles;
	/** Caller-driven regions: tiles that became resident, with their generation. */
	TMap<FIntPoint, uint64> LoadedTiles;
	/** Caller-driven regions: tiles that left the navmesh. A tile loaded again later is in LoadedTiles too. */
	TSet<FIntPoint> UnloadedTiles;
	/** Streaming regions: the latest target of every tile that tile requests changed. */
	TMap<FIntPoint, FCustomNavTileTarget> Tiles;
	/** Bounds or settings were replaced: every tile starts over. */
	uint8 bIsReset : 1 = 0;
	/** The region has geometry the builder has not seen yet. */
	uint8 bHasNewGeometry : 1 = 0;
};
