// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Runtime/CustomNavigationGeometryLease.h"

/** Input geometry of one tile coordinate of a caller-driven region. */
struct FCustomNavCoordinateInput
{
	/** Never null; holds no chunk when the coordinate is known to be empty. */
	FCustomNavGeometryLeasePtr Geometry;
	/** Revision of the submission that set it. */
	uint64 Revision = 0;
};

using FCustomNavCoordinateInputMap = TMap<FIntPoint, FCustomNavCoordinateInput>;
/** Immutable once shared: a submission that changes the input of a region replaces the whole map. */
using FCustomNavCoordinateInputMapPtr = TSharedPtr<const FCustomNavCoordinateInputMap, ESPMode::ThreadSafe>;
