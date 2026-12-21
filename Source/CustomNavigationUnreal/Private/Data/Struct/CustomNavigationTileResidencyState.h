// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationTileResidency.h"
#include "Data/Struct/CustomNavigationCoordinateInput.h"

/** Resident tiles of a caller-driven region and their generation: the revision of the submission that loaded them. */
using FCustomNavResidentTileMap = TMap<FIntPoint, uint64>;
/** Immutable once shared: a submission that changes residency replaces the whole map. */
using FCustomNavResidentTileMapPtr = TSharedPtr<const FCustomNavResidentTileMap, ESPMode::ThreadSafe>;

/**
 * Tiles and input of a runtime region as its accepted submissions left them; guarded by the runtime lock. The maps are
 * shared, so a submission plans its change outside the lock and a build turn reads them without copying.
 */
struct FCustomNavTileResidencyState
{
	ECustomNavTileResidency Mode = ECustomNavTileResidency::AllTiles;
	/** Null while no tile is resident. */
	FCustomNavResidentTileMapPtr ResidentTiles;
	/** Input of every coordinate that has one; null while none has. */
	FCustomNavCoordinateInputMapPtr Inputs;
	/** Counts the accepted changes of the maps, so a submission notices one made while it planned its own. */
	uint64 Stamp = 0;

	int32 NumResidentTiles() const { return ResidentTiles.IsValid() ? ResidentTiles->Num() : 0; }
};
