// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/CustomNavigationTypes.h"

/** One accepted region submission, from its submission until its result is collected. */
struct FCustomNavBuildRecord
{
	FCustomNavRegionKey Key;
	uint64 RegionInstanceId = 0;
	uint64 Revision = 0;
	/** Set once Status is final. */
	uint8 bIsFinished : 1 = 0;
	ECustomNavBuildStatus Status = ECustomNavBuildStatus::None;
	FCustomNavDiagnostics Diagnostics;
};
