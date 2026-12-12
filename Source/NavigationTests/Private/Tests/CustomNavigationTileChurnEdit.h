// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

/** A geometry change repeated while FCustomNavTileChurnSimulation runs frames. */
struct FCustomNavTileChurnEdit
{
	/** Names the case in test messages. */
	FString Name;
	/** Passed to InvalidateGeometry. */
	FBox Bounds = FBox(ForceInit);
	/** Frames from one change to the next; 0 = no changes. */
	int32 FramePeriod = 0;
};

#endif
