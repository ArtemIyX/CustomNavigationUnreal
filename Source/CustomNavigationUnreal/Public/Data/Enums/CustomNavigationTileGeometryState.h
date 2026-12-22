// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationTileGeometryState.generated.h"

/** What FCustomNavRuntime knows about the input geometry of one tile coordinate of a streaming region. */
UENUM(BlueprintType)
enum class ECustomNavTileGeometryState : uint8
{
	/** Never declared, or withdrawn. A tile that reads the coordinate cannot be baked. */
	Missing,
	/** The caller declared that the coordinate has no geometry. Tiles that read it are baked without any from it. */
	ExplicitlyEmpty,
	/** The runtime holds the geometry of the coordinate. */
	Available
};
