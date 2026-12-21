// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationTileResidency.generated.h"

/** Which tiles of a region of FCustomNavRuntime are part of its navmesh, and who decides. */
UENUM(BlueprintType)
enum class ECustomNavTileResidency : uint8
{
	/** Every tile of the grid is built from the geometry of the region submission and its updates. */
	AllTiles,
	/**
	 * The caller loads and unloads tiles and supplies their geometry per tile coordinate with
	 * FCustomNavRuntime::SubmitTileResidency. The region starts with no tile and no geometry.
	 */
	CallerDriven
};
