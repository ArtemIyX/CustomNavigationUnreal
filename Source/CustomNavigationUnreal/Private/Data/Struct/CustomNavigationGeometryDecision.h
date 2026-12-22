// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationTileContribution.h"

/** How admission accepts a tile geometry request. */
struct FCustomNavGeometryDecision
{
	/** Grid captured before preparing geometry; zero until the first admission pass. */
	uint64 GridRevision = 0;
	/** What the coordinate contributes from now on. Its geometry is reserved and measured outside the lock. */
	FCustomNavTileContribution Contribution;
	/** The coordinate is not in the requested state already. */
	uint8 bIsChange : 1 = 0;
};
