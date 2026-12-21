// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

class ICustomNavRuntimeProbe;

/**
 * Limits of one FCustomNavRuntime, fixed for its lifetime. A request counts from its submission until its result is
 * collected, so a consumer that stops collecting cannot make the runtime grow past them.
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
	/** Region submissions that are waiting, running or finished and not collected. */
	int32 MaxBuildRequests = DefaultMaxBuildRequests;
	/**
	 * Geometry held for unfinished builds [bytes]. Every submission counts its chunks in full, also when it shares them
	 * with another one. An update needs room next to the geometry of the build it replaces. A build that was cancelled or
	 * replaced while the builder worked on it counts until the builder stops reading its geometry, which can be after its
	 * result was collected. The input geometry of a caller-driven region counts for as long as its coordinate has input,
	 * because rebuilding a neighbour reads it again.
	 */
	FByteCount MaxGeometryBytes = DefaultMaxGeometryBytes;
	/** Regions that exist at the same time. Each keeps its published mesh and the tile data needed to rebuild a part. */
	int32 MaxRegions = DefaultMaxRegions;
	/**
	 * Resident tiles of all caller-driven regions together. Each keeps its baked tile data for later publications. A
	 * request that loads tiles past the limit is refused with QueueFull; unloading is always accepted.
	 */
	int32 MaxResidentTiles = DefaultMaxResidentTiles;
	/**
	 * Meshes that are no longer current but are still held by a reader [bytes]. While they reach the limit, submissions
	 * that publish a new mesh are refused with QueueFull, so a stalled reader cannot make the runtime keep every revision.
	 * Requests that only unload tiles are still accepted and may exceed the limit by the meshes they replace.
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
