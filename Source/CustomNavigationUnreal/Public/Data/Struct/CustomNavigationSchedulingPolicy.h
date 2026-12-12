// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/**
 * When dirty regions are built. Defaults are tuning starting points, not measured targets.
 *
 * Without starvation: a region that keeps changing still gets a build at least every MaxLatencySeconds,
 * and once it has gone that long without any published update a running build is no longer cancelled by new
 * geometry changes; its result is published as stale (bPublishedIsStale) and the newest revision builds next.
 * A tiled region is not one build but a batch of them: there the whole batch is protected. Its missing tiles are
 * collected together, and it publishes the geometry of that moment as stale.
 * See bPublishStaleUnderChurn for what disqualifies a build.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavSchedulingPolicy
{
	/** A dirty region waits until it has had no new change for this long, so a burst of changes produces one build. */
	double DebounceSeconds = 0.1;
	/** ...but never longer than this after its first unbuilt change. Also the starvation threshold (see above). */
	double MaxLatencySeconds = 1.0;
	/** Regions allowed in the pending queue at once; more become Deferred (FIFO). 0 = no limit. */
	int32 MaxPendingRegions = 64;
	/**
	 * Allows the starvation guard to publish an obsolete build as stale. Only geometry churn qualifies: a build is never
	 * published if providers were registered or unregistered, the region's bounds or settings changed, the region was
	 * re-created, or the world origin moved after it was dispatched. False = obsolete builds are always discarded.
	 */
	bool bPublishStaleUnderChurn = true;

	/** Snapshot memory budget for forming a frozen batch. Larger batches collect incrementally. 0 disables freezing. */
	uint64 MaxFrozenSnapshotBytes = 256ull * 1024 * 1024;
};
