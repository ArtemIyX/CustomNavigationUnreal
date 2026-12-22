// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationTileInputSource.generated.h"

/** Where a loaded tile of a streaming region takes its input from. */
UENUM(BlueprintType)
enum class ECustomNavTileInputSource : uint8
{
	/** From the geometry of its own load or update request, and from nothing else. */
	Request,
	/** From the geometry declared with FCustomNavRuntime::SubmitTileGeometry, that of its neighbours included. */
	Registry
};
