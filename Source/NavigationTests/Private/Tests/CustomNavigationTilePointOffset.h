// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

/** A distance from the grid minimum along one axis and the tile index that owns it. */
struct FCustomNavTilePointOffset
{
	double FromGridMin = 0.0;
	int32 ExpectedIndex = INDEX_NONE;
};

#endif
