// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationTileGeometryState.h"

/** One tile coordinate whose declared geometry a tile was baked from, as it was at that time. */
struct FCustomNavTileContributor
{
	FIntPoint Coord = FIntPoint::ZeroValue;
	ECustomNavTileGeometryState State = ECustomNavTileGeometryState::Missing;
	/** Input revision of the coordinate. */
	uint64 InputRevision = 0;
};
