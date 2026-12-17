// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationQueryKind.h"
#include "Data/Struct/CustomNavigationQueryRequest.h"
#include "Data/Struct/CustomNavigationQueryResult.h"
#include "Data/Struct/CustomNavigationRegionKey.h"

/** One accepted query submission, from its submission until its result is collected. */
struct FCustomNavQueryRecord
{
	ECustomNavQueryKind Kind = ECustomNavQueryKind::Path;
	/** Region the query searches; kept apart from Request, which moves to the worker when the query starts. */
	FCustomNavRegionKey Key;
	/** Region the query was submitted against; 0 when there was none in its coordinate frame. */
	uint64 RegionInstanceId = 0;
	FCustomNavQueryRequest Request;
	/** Worst-case bytes while queued, or retained result bytes when done. A running query owns its own reservation. */
	int64 ReservedBytes = 0;
	int32 WorkerIndex = INDEX_NONE;
	/** Set once Result is final. */
	uint8 bIsFinished : 1 = 0;
	FCustomNavQueryResult Result;
};
