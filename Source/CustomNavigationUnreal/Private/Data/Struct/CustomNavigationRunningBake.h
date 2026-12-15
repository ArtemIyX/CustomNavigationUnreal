// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationCancellation.h"

/** The tile the builder bakes for a region right now. */
struct FCustomNavRunningBake
{
	FIntPoint Coord = FIntPoint(INDEX_NONE, INDEX_NONE);
	/** Null while nothing is baked. */
	TSharedPtr<FCustomNavCancellation, ESPMode::ThreadSafe> Cancellation;
};
