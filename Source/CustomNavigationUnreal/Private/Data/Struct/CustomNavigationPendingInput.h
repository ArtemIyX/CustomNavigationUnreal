// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/** What the submissions of a region since the builder's last turn changed for it. Later submissions merge into it. */
struct FCustomNavPendingInput
{
	/** Tiles touched by updates. */
	TSet<FIntPoint> DirtyTiles;
	/** Bounds or settings were replaced: every tile starts over. */
	uint8 bIsReset : 1 = 0;
	/** The region has geometry the builder has not seen yet. */
	uint8 bHasNewGeometry : 1 = 0;
};
