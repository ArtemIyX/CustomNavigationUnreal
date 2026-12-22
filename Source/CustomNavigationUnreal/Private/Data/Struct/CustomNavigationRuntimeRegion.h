// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Build/CustomNavigationTileGrid.h"
#include "Data/Enums/CustomNavigationRegionMode.h"
#include "Data/Struct/CustomNavigationBuildOutcome.h"
#include "Data/Struct/CustomNavigationMeshAllocationSizes.h"
#include "Data/Struct/CustomNavigationPendingInput.h"
#include "Data/Struct/CustomNavigationRunningBake.h"
#include "Data/Struct/CustomNavigationTileResidencyState.h"
#include "Data/Struct/CustomNavigationTileSlot.h"
#include "Runtime/CustomNavigationGeometryLease.h"
#include "Runtime/CustomNavigationGeometryRegistry.h"
#include "Runtime/CustomNavigationRegionBuild.h"

/** A region of FCustomNavRuntime as every thread sees it; guarded by the lock of FCustomNavRuntimeState. */
struct FCustomNavRuntimeRegion
{
	/** Unique in the runtime: a region removed and submitted again, or moved to another frame, gets a new id. */
	uint64 InstanceId = 0;
	uint64 CoordinateFrame = 0;
	ECustomNavRegionMode Mode = ECustomNavRegionMode::Full;
	FCustomNavRegionRequest Request;
	/** Grid of Request, to find the tiles an update touches. */
	FCustomNavTileGrid Grid;
	/** Revision assigned when the grid was last replaced by SubmitRegion. */
	uint64 GridRevision = 0;
	/** Revision of the latest accepted submission that changes the mesh. */
	uint64 Revision = 0;
	/**
	 * Id of the unfinished build, 0 when Outcome is final for Revision. For a full region it is the handle of the region
	 * submission. The build of a streaming region has no handle of its own: its tile requests wait in TileSlots.
	 */
	uint64 BuildId = 0;
	FCustomNavBuildOutcome Outcome;
	FCustomNavPendingInput Pending;
	/** Streaming regions only: tiles that are loaded, were loaded by the last build, or have requests waiting. */
	TMap<FIntPoint, FCustomNavTileSlot> TileSlots;
	/** Streaming regions only: geometry declared per tile coordinate. Independent of what is loaded. */
	FCustomNavGeometryRegistry GeometryRegistry;
	/** Streaming regions only: the unfinished geometry request of a coordinate, which waits for the region's build. */
	TMap<FIntPoint, FCustomNavRequestHandle::FId> GeometryRequests;
	/** Geometry of the latest submission; released as soon as no tile needs it any more. */
	FCustomNavGeometryLeasePtr Geometry;
	/** Shared with the builder thread, which alone looks inside. */
	FCustomNavRegionBuildPtr Build;
	TSharedPtr<FCustomNavCancellation, ESPMode::ThreadSafe> PreparationCancellation;
	FCustomNavRunningBake RunningBake;
	FCustomNavTileResidencyState Residency;
	/** Size of Outcome.Mesh, measured before it was published [bytes]. */
	FCustomNavMeshAllocationSizes MeshBytes;
	/** Tile data the builder keeps for the region, as of its latest turn [bytes]. */
	int64 TileCacheBytes = 0;

	/** The latest submission was built: the outcome is a mesh or a region without walkable ground. */
	[[nodiscard]] bool IsSettled() const;
};
