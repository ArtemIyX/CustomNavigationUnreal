// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/** Frees Detour tile data that no navmesh has taken over, with dtFree, for TUniquePtr. */
struct FCustomNavDetourTileDataDeleter
{
	void operator()(uint8* Data) const;
};
