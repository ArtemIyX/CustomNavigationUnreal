// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/CustomNavigationTypes.h"
#include "Data/Struct/CustomNavigationTileResidencyState.h"

/**
 * One tile residency submission planned against a captured region. The maps are new and complete; the revision of
 * loaded tiles and set inputs is filled in when the change is applied under the lock.
 */
struct FCustomNavResidencyChange
{
	TSharedPtr<FCustomNavResidentTileMap, ESPMode::ThreadSafe> ResidentTiles;
	TSharedPtr<FCustomNavCoordinateInputMap, ESPMode::ThreadSafe> Inputs;
	/** Coordinates whose input the change sets. */
	TArray<FIntPoint> SetCoords;
	/** Tiles that become resident. */
	TArray<FIntPoint> LoadedTiles;
	/** Tiles that stop being resident. */
	TArray<FIntPoint> UnloadedTiles;
	/** Resident tiles that stay resident and read an input that changed. */
	TSet<FIntPoint> DirtyTiles;
	/** Resident tiles that would read a coordinate without input. Empty when the change can be applied. */
	FCustomNavDiagnostics MissingInputs;
	uint8 bHasRemovedInput : 1 = 0;

	[[nodiscard]] bool HasMissingInput() const { return MissingInputs.HasErrors(); }
	/** Some tile becomes or stops being resident, or has to be baked again. */
	[[nodiscard]] bool ChangesTiles() const
	{
		return !LoadedTiles.IsEmpty() || !UnloadedTiles.IsEmpty() || !DirtyTiles.IsEmpty();
	}
	[[nodiscard]] bool ChangesInput() const { return !SetCoords.IsEmpty() || bHasRemovedInput; }
	/**
	 * The change only frees resources: it unloads tiles or forgets input and adds nothing. Such a change is accepted past
	 * the request and retained mesh limits, so the caller can always shrink the runtime.
	 */
	[[nodiscard]] bool IsRelease() const
	{
		return LoadedTiles.IsEmpty() && DirtyTiles.IsEmpty() && SetCoords.IsEmpty()
			&& (!UnloadedTiles.IsEmpty() || bHasRemovedInput);
	}
};
