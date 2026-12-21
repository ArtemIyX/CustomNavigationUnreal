// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationTileKey.h"

/** Input of FCustomNavRuntime::SubmitTileUnload: removes one tile, with its connections, from a streaming region. */
struct FCustomNavTileUnloadRequest
{
	FCustomNavTileKey Key;
	/** Generation from the accepted load. A pending unload joins only the same generation; another is StaleRevision. */
	uint64 ExpectedGeneration = 0;
};
