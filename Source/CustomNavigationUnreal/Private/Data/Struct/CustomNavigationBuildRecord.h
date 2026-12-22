// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/CustomNavigationTypes.h"
#include "Data/Struct/CustomNavigationTileKey.h"

/** One accepted region submission or tile request, from its submission until its result is collected. */
struct FCustomNavBuildRecord
{
	FCustomNavRegionKey Key;
	uint64 RegionInstanceId = 0;
	/**
	 * Revision the submission was built for. A finished tile request holds the revision of the publication that carries
	 * it, or zero when nothing was published for it.
	 */
	uint64 Revision = 0;
	/** Tile requests only: the tile and the generation the request targets. */
	FCustomNavTileKey Tile;
	uint64 Generation = 0;
	/** Geometry requests only: input revision of the coordinate. */
	uint64 InputRevision = 0;
	/** Set once Status is final. */
	uint8 bIsFinished : 1 = 0;
	uint8 bIsTile : 1 = 0;
	/** A tile request that declares geometry instead of changing the tile. */
	uint8 bIsGeometry : 1 = 0;
	ECustomNavBuildStatus Status = ECustomNavBuildStatus::None;
	FCustomNavDiagnostics Diagnostics;
};
