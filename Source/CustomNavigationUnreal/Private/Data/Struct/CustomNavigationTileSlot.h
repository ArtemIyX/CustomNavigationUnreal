// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"
#include "Data/Struct/CustomNavigationTileTarget.h"

/** One tile of a streaming region as admission sees it. Guarded by the lock of FCustomNavRuntimeState. */
struct FCustomNavTileSlot
{
	using FRequestId = FCustomNavRequestHandle::FId;

	/** What the latest accepted change asks the tile to be. */
	FCustomNavTileTarget Target;
	/** Updated when admission stages the target. */
	uint8 bIsBakeable : 1 = 0;
	/** What the last finished build of the region was for. A cancel brings it back when nothing waits for Target. */
	FCustomNavTileTarget Settled;
	/** Unfinished requests that wait for the build that publishes Target. Duplicates share it. */
	TArray<FRequestId> Waiting;
	/** Generation targeted by an unfinished unload. */
	FCustomNavTileTarget::FGeneration PendingUnloadGeneration = FCustomNavTileTarget::UnloadedGeneration;
};
