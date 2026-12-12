// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationTypes.h"

/**
 * Region state captured before providers collect geometry for a build. Providers may re-enter the subsystem, so the
 * collected geometry is used only if the region still matches the stamp afterwards; the build token is made from it.
 */
struct FCustomNavCollectionStamp
{
	FCustomNavRegionKey Key;
	uint64 InstanceId = 0;
	uint64 DesiredRevision = 0;
	uint64 OriginGeneration = 0;
	uint64 InputGeneration = 0;
	uint64 RegistryGeneration = 0;
	/** Tile being collected, or INDEX_NONE on both axes for a single-region build. */
	FIntPoint TileCoord = FIntPoint(INDEX_NONE, INDEX_NONE);
};
