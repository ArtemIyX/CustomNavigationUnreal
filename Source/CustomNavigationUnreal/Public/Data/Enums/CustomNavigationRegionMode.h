// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationRegionMode.generated.h"

/** Which tiles of a region of FCustomNavRuntime are built, and from what. */
UENUM(BlueprintType)
enum class ECustomNavRegionMode : uint8
{
	/** Every tile of the grid is built from the geometry of the region submission and its updates. */
	Full,
	/**
	 * The grid starts with every tile unloaded. The caller loads, updates and unloads single tiles with their own geometry
	 * through FCustomNavRuntime::SubmitTileLoad, SubmitTileUpdate and SubmitTileUnload.
	 */
	Streaming
};
