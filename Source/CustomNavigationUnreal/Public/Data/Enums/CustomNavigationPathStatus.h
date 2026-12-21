// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationPathStatus.generated.h"

/** Outcome of a path query, synchronous or through FCustomNavRuntime. Only Complete and Partial come with waypoints. */
UENUM(BlueprintType)
enum class ECustomNavPathStatus : uint8
{
	/** No query has run. */
	None,
	/** The route reaches the goal's projection onto the navmesh. */
	Complete,
	/** The goal cannot be reached; the route ends at the reachable navmesh point closest to it. */
	Partial,
	/** The request itself is malformed: no region id, non-finite points, a non-positive extent or invalid limits. */
	InvalidInput,
	/** The region has no current navmesh for the agent profile: not built yet, rebuilding, failed or removed. */
	MeshUnavailable,
	/** No walkable polygon lies within the projection extent around the start. */
	StartOffMesh,
	/** No walkable polygon lies within the projection extent around the goal. */
	GoalOffMesh,
	/** The search ran out of nodes or the corridor or waypoint buffers were too small for the route. */
	QueryLimitExceeded,
	/** Detour reported an unexpected failure. */
	QueryFailed,
	/** FCustomNavRuntime only: the query was cancelled, or the runtime shut down before it finished. */
	Cancelled,
	/**
	 * FCustomNavRuntime, caller-driven regions: no walkable polygon around the start, and the projection box around it
	 * reaches a tile of the region that is not loaded, so the surface may be there. StartOffMesh when the box lies on
	 * loaded tiles only.
	 */
	StartUnloaded,
	/** The same for the goal. */
	GoalUnloaded
};
