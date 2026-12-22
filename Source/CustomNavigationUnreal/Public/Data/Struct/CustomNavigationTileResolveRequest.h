// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationRegionKey.h"

/** Input of FCustomNavRuntime::ResolveTile. */
struct FCustomNavTileResolveRequest
{
	FCustomNavRegionKey Region;
	/** The frame Point is in; must be the one the region was submitted in. */
	uint64 CoordinateFrame = 0;
	/** World location in that frame. Its height selects nothing: all storeys over one tile share its key. */
	FVector Point = FVector::ZeroVector;
	/** If set, resolve only against this grid identity from SubmitRegion or an earlier ResolveTile. */
	TOptional<uint64> ExpectedGridRevision;
};
