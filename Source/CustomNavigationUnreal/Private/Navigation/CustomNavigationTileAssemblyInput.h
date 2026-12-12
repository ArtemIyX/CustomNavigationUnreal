// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Navigation/CustomNavigationTileCandidate.h"

class FCustomNavTileGrid;

/** What FCustomNavTileAssembler needs to build the candidate navmesh of one tiled region publication. */
struct FCustomNavTileAssemblyInput
{
	FCustomNavRegionKey Key;
	/** Desired revision the candidate is published for. */
	uint64 Revision = 0;
	/** Grid of the region; required, must outlive the call. */
	const FCustomNavTileGrid* Grid = nullptr;
	/** Non-empty tiles in grid order. */
	TArray<FCustomNavTileCandidate> Tiles;
};
