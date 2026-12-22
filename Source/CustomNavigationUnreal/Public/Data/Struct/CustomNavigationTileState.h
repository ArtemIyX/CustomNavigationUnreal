// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationTileGeometryState.h"
#include "Data/Enums/CustomNavigationTileQueryState.h"

/** One tile of a streaming region at one moment: what queries see of it and what is known about its geometry. */
struct FCustomNavTileState
{
	ECustomNavTileQueryState Query = ECustomNavTileQueryState::Unloaded;
	ECustomNavTileGeometryState Geometry = ECustomNavTileGeometryState::Missing;
	/** Revision of the last declaration or withdrawal of the tile's geometry; zero before the first one. */
	uint64 InputRevision = 0;
	/** Generation of a loaded tile; zero for an unloaded one. */
	uint64 Generation = 0;
	/** Coordinates a loaded tile with ECustomNavTileInputSource::Registry waits for, in grid order. */
	TArray<FIntPoint> MissingInput;
};
