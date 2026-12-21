// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationQueryStatus.generated.h"

/** Outcome of a projection, raycast or reachability query of FCustomNavRuntime. */
UENUM(BlueprintType)
enum class ECustomNavQueryStatus : uint8
{
	/** No query has run. */
	None,
	/** The query ran on the current mesh. The typed result says what it found. */
	Success,
	/**
	 * No polygon that passes the area filter lies in the search box: around the point of a projection, or around the
	 * start of a raycast or reachability search that names no start polygon.
	 */
	NoSurface,
	/** The start polygon belongs to another mesh revision, names no polygon or is excluded by the area filter. */
	InvalidStart,
	/** The request is malformed, or a point is outside the float range of the searched mesh. */
	InvalidInput,
	/** The region has no current navmesh for the agent profile: not built yet, rebuilding, failed or removed. */
	MeshUnavailable,
	/** A raycast crosses more polygons than it may visit, or a result needs more memory than the runtime allows. */
	QueryLimitExceeded,
	/** Detour reported an unexpected failure. */
	QueryFailed,
	/** The query was cancelled, or the runtime shut down before it finished. */
	Cancelled,
	/**
	 * Caller-driven regions: no polygon that passes the filter in the search box, and the box reaches a tile of the region
	 * that is not loaded, so the surface may be there. NoSurface when the box lies on loaded tiles only.
	 */
	Unloaded
};
