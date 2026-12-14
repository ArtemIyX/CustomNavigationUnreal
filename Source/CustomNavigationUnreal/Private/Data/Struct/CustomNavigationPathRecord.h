// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationPathRequest.h"
#include "Data/Struct/CustomNavigationPathResult.h"

/** One accepted path submission, from its submission until its result is collected. */
struct FCustomNavPathRecord
{
	FCustomNavPathRequest Request;
	/** Region the query was submitted against; 0 when there was none in its coordinate frame. */
	uint64 RegionInstanceId = 0;
	/** Share of the path result budget: the worst case until the query finishes, then the size of its waypoints. */
	int64 ReservedBytes = 0;
	/** Set once Result is final. */
	uint8 bIsFinished : 1 = 0;
	FCustomNavPathResult Result;
};
