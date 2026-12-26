// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationTileInputSource.h"
#include "Runtime/CustomNavigationGeometryLease.h"

/** A loaded tile of a streaming region as the builder knows it. Used by the builder thread only. */
struct FCustomNavBuilderTile
{
	uint64 Generation = 0;
	uint64 InputRevision = 0;
	/** FCustomNavTileTarget::DesiredRevision of the change that gave the tile its input. */
	uint64 DesiredRevision = 0;
	ECustomNavTileInputSource Source = ECustomNavTileInputSource::Request;
	/** Null for a tile that reads the registry. */
	FCustomNavGeometryLeasePtr Geometry;
	/** The tile index of Geometry was built for the region grid, or there is no Geometry to index. */
	uint8 bIsIndexed : 1 = 0;
};
