// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationTileQueryState.generated.h"

/** Whether queries can use one tile of a streaming region. Independent of ECustomNavTileGeometryState. */
UENUM(BlueprintType)
enum class ECustomNavTileQueryState : uint8
{
	/** Not loaded: no query sees the tile, whatever geometry the runtime holds for it. */
	Unloaded,
	/** Loaded but not published: its region is building or failed to build, or some of its input is missing. */
	Pending,
	/** Published without walkable ground. */
	ResidentEmpty,
	/** Published with walkable polygons. */
	ResidentMesh
};
