// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

class ICustomNavRuntimeProbe;

/**
 * Limits of one FCustomNavRuntime, fixed for its lifetime. A request counts from its submission until its result is
 * collected. Release-only residency changes may exceed the build request limit by a bounded amount.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavRuntimeConfig
{
	using FByteCount = int64;

	static constexpr int32 DefaultMaxPathRequests = 4096;
	static constexpr int32 DefaultMaxBuildRequests = 256;
	static constexpr int32 DefaultMaxRegions = 64;
	static constexpr int32 MaxQueryWorkers = 4;
	static constexpr int32 DefaultNumQueryWorkers = 4;
	static constexpr FByteCount DefaultMaxPathResultBytes = 32ll * 1024ll * 1024ll;
	static constexpr FByteCount DefaultMaxGeometryBytes = 256ll * 1024ll * 1024ll;
	static constexpr int32 DefaultMaxResidentTiles = 4096;
	static constexpr FByteCount DefaultMaxRetainedMeshBytes = 512ll * 1024ll * 1024ll;

	/**
	 * Queries that are queued, running or finished and not collected: paths, projections, raycasts and reachability
	 * searches share this limit and one queue.
	 */
	int32 MaxPathRequests = DefaultMaxPathRequests;
	/**
	 * Result memory of paths and reachability searches [bytes]. A query reserves room for its MaxWaypoints or MaxPolygons
	 * when submitted, then gives back what its result did not use. A cancelled running query keeps its reservation until
	 * the worker has discarded the result. Projections and raycasts reserve nothing.
	 */
	FByteCount MaxPathResultBytes = DefaultMaxPathResultBytes;
	/** Region submissions and tile requests waiting, running or uncollected; release-only residency changes may exceed this limit. */
	int32 MaxBuildRequests = DefaultMaxBuildRequests;
	/**
	 * Geometry held for unfinished builds [bytes]. Every submission counts its chunks in full, also when it shares them
	 * with another one. An update needs room next to the geometry of the build it replaces. A build that was cancelled or
	 * replaced while the builder worked on it counts until the builder stops reading its geometry, which can be after its
	 * result was collected. The input of a caller-driven coordinate counts for as long as it has input, because rebaking
	 * a neighbour reads it again. Own input of a loaded streaming tile counts while loaded. Declared geometry and its
	 * measured chunk bounds count from preparation until the declaration is withdrawn or replaced and all readers drain.
	 */
	FByteCount MaxGeometryBytes = DefaultMaxGeometryBytes;
	/** Regions that exist at the same time. Each keeps its published mesh and the tile data needed to rebuild a part. */
	int32 MaxRegions = DefaultMaxRegions;
	/**
	 * Desired resident tiles of all caller-driven regions together. Each keeps its baked tile data for later publications. A
	 * request that loads tiles past the limit is refused with QueueFull; unloading is always accepted.
	 */
	int32 MaxResidentTiles = DefaultMaxResidentTiles;
	/**
	 * Soft admission threshold for retired region meshes and independently held Detour allocations [bytes]. Submissions except
	 * release-only changes are refused with QueueFull when the threshold is reached at admission. Later retirements can
	 * cross the threshold.
	 */
	FByteCount MaxRetainedMeshBytes = DefaultMaxRetainedMeshBytes;
	/** Automation tests only: called on navigation workers, see ICustomNavRuntimeProbe. */
	TSharedPtr<ICustomNavRuntimeProbe, ESPMode::ThreadSafe> ProbeForTesting;
	/** Independent query workers. Set to one for serial completion. */
	int32 NumQueryWorkers = DefaultNumQueryWorkers;

	/** Conservative waypoint allocation charge for a query with this waypoint limit. */
	[[nodiscard]] static FByteCount EstimatePathResultBytes(int32 MaxWaypoints);
	/** Conservative polygon allocation charge for a reachability search with this output limit. */
	[[nodiscard]] static FByteCount EstimateReachabilityResultBytes(int32 MaxPolygons);
	/** Conservative charge for an allocation of Bytes with this alignment, rounded the way the allocator rounds it. */
	[[nodiscard]] static FByteCount EstimateAllocationBytes(SIZE_T Bytes, uint32 Alignment);

	/** Every limit must be positive. */
	[[nodiscard]] bool IsValid() const;
};
