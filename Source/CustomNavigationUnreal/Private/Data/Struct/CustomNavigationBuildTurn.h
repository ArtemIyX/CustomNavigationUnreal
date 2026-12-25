// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationTileResidency.h"
#include "Data/Enums/CustomNavigationRegionMode.h"
#include "Data/Struct/CustomNavigationCancellation.h"
#include "Data/Struct/CustomNavigationCoordinateInput.h"
#include "Data/Struct/CustomNavigationPendingInput.h"
#include "Data/Struct/CustomNavigationRegionRequest.h"
#include "Runtime/CustomNavigationGeometryLease.h"
#include "Runtime/CustomNavigationGeometryRegistry.h"
#include "Runtime/CustomNavigationRegionBuild.h"

/**
 * One step of the builder for one region: a copy of everything the step needs, taken under the lock. It bakes one tile
 * or publishes, so submissions, cancels and other regions never wait for a whole region.
 */
struct FCustomNavBuildTurn
{
	FCustomNavRegionRequest Request;
	uint64 RegionInstanceId = 0;
	uint64 CoordinateFrame = 0;
	ECustomNavRegionMode Mode = ECustomNavRegionMode::Full;
	/** Revision that last replaced the region's grid. */
	uint64 GridRevision = 0;
	uint64 Revision = 0;
	/** Build the step belongs to. The step's outcome counts only while the region still works on this build. */
	uint64 BuildId = 0;
	/** Moved out of the region: merged into Build at the start of the step. */
	FCustomNavPendingInput Pending;
	/** Work that cannot be reused when the build is superseded. */
	TSharedPtr<FCustomNavCancellation, ESPMode::ThreadSafe> PreparationCancellation;
	FCustomNavGeometryLeasePtr Geometry;
	FCustomNavRegionBuildPtr Build;
	ECustomNavTileResidency Residency = ECustomNavTileResidency::AllTiles;
	/** Caller-driven regions: input of every coordinate as of the turn; null while none has. */
	FCustomNavCoordinateInputMapPtr Inputs;
	/** Streaming regions: geometry declared per tile coordinate, as of the turn. */
	FCustomNavGeometryRegistry GeometryRegistry;
};
