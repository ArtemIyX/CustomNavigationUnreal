// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationTileGeometryState.h"
#include "Runtime/CustomNavigationGeometryLease.h"

/** What one tile coordinate of a streaming region adds to the input of the tiles that read it. */
struct FCustomNavTileContribution
{
	ECustomNavTileGeometryState State = ECustomNavTileGeometryState::Missing;
	/** Revision of the last change; kept while the geometry is missing, so revisions of a coordinate never go back. */
	uint64 Revision = 0;
	/** Set only while Available. */
	FCustomNavGeometryLeasePtr Geometry;
	/** Extent of Geometry; invalid when there is none. */
	FBox Bounds = FBox(ForceInit);
	/** Extent of every chunk of Geometry, in its order. Shared, because every change copies the whole map. */
	TSharedPtr<const TArray<FBox>, ESPMode::ThreadSafe> ChunkBounds;
};

using FCustomNavTileContributionMap = TMap<FIntPoint, FCustomNavTileContribution>;
/** Immutable once shared: a change replaces the whole map, so a running bake keeps what it started with. */
using FCustomNavTileContributionMapPtr = TSharedPtr<const FCustomNavTileContributionMap, ESPMode::ThreadSafe>;
