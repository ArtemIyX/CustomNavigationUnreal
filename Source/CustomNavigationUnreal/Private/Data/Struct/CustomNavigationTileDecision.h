// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationBuildStatus.h"
#include "Data/Enums/CustomNavigationTileTransition.h"
#include "Runtime/CustomNavigationGeometryLease.h"

/** How admission accepts a tile request. */
struct FCustomNavTileDecision
{
	ECustomNavTileTransition Transition = ECustomNavTileTransition::Change;
	/** Generation the request targets; zero for a load that changes the tile until it is given a new one. */
	uint64 Generation = 0;
	/** Grid captured before preparing geometry; zero until the first admission pass. */
	uint64 GridRevision = 0;
	/** Status of a request that completes at once. */
	ECustomNavBuildStatus CompleteStatus = ECustomNavBuildStatus::Success;
	/** Input of a load or update that changes the tile, reserved outside the lock. */
	FCustomNavGeometryLeasePtr Geometry;
};
