// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Build/CustomNavigationTileGrid.h"
#include "Data/Struct/CustomNavigationTileResidencyState.h"

/** What a tile residency submission read of its region under the lock, to plan its change outside it. */
struct FCustomNavResidencyCapture
{
	FCustomNavTileGrid Grid;
	/** The region's grid revision: a region submitted again in between is a different region. */
	uint64 GridRevision = 0;
	FCustomNavTileResidencyState Residency;
};
