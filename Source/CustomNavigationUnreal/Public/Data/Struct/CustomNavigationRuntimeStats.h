// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/** What counts against the limits of FCustomNavRuntimeConfig at one moment. */
struct FCustomNavRuntimeStats
{
	/** Queries of every kind (paths, projections, raycasts, reachability) without a collected result. */
	int32 NumPathRequests = 0;
	/**
	 * Waypoint and reachable polygon bytes reserved for queued or running searches, including cancelled work still
	 * draining, or held by results.
	 */
	int64 PathResultBytes = 0;
	/** Region submissions without a collected result. */
	int32 NumBuildRequests = 0;
	/** Geometry held for unfinished builds and as input of caller-driven regions [bytes]. */
	int64 GeometryBytes = 0;
	int32 NumRegions = 0;
	/** Resident tiles of all caller-driven regions. */
	int32 NumResidentTiles = 0;
	/** Estimated allocated Detour and debug payload of cached and staged tiles, sampled after the latest turn [bytes]. */
	int64 TileCacheBytes = 0;
	/** Retired region meshes and independently held Detour allocations still held by readers [bytes]. */
	int64 RetainedMeshBytes = 0;
#if WITH_DEV_AUTOMATION_TESTS
	/** Pending queue entries, including cancelled IDs awaiting compaction. */
	int32 NumQueuedPathIdsForTesting = 0;
#endif
};
