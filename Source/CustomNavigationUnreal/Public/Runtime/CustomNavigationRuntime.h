// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationBuildCompletion.h"
#include "Data/Struct/CustomNavigationPathCompletion.h"
#include "Data/Struct/CustomNavigationPathSubmission.h"
#include "Data/Struct/CustomNavigationProjectionCompletion.h"
#include "Data/Struct/CustomNavigationProjectionSubmission.h"
#include "Data/Struct/CustomNavigationRaycastCompletion.h"
#include "Data/Struct/CustomNavigationRaycastSubmission.h"
#include "Data/Struct/CustomNavigationReachabilityCompletion.h"
#include "Data/Struct/CustomNavigationReachabilitySubmission.h"
#include "Data/Struct/CustomNavigationRegionBuildRequest.h"
#include "Data/Struct/CustomNavigationRegionMesh.h"
#include "Data/Struct/CustomNavigationRegionUpdateRequest.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"
#include "Data/Struct/CustomNavigationRuntimeConfig.h"
#include "Data/Struct/CustomNavigationRuntimeStats.h"
#include "Data/Struct/CustomNavigationSubmitResult.h"
#include "Data/Struct/CustomNavigationTileResidencyRequest.h"
#include "HAL/CriticalSection.h"
#include "Templates/UniquePtr.h"

class FCustomNavBuildWork;
class FCustomNavQueryWorker;
class FCustomNavRuntimeState;
class FCustomNavWorkerThread;

/**
 * Tiled navigation without a world: takes immutable geometry and query requests from any thread and returns results
 * through handles the caller polls. It needs no UWorld, no tick and no callback, and never touches the game thread.
 *
 * The builder bakes tiles and publishes meshes. Configured query workers search the published meshes: paths, point
 * projections, raycasts and reachability searches share one queue, its limits and its FIFO order. All workers sleep while
 * there is no work.
 *
 * Every accepted submission yields exactly one terminal result, which waits until it is collected. Until then it counts
 * against the limits of FCustomNavRuntimeConfig, and a submission over a limit is refused at once with QueueFull.
 *
 * Only current meshes are used. From the moment a region submission is accepted until its build succeeds the region has no
 * mesh. Every query result names the revision it was found on, and collection checks it against the current mesh when it
 * extracts the result: a result of a mesh that was replaced or removed meanwhile is collected as MeshUnavailable.
 *
 * Every method is thread-safe. Destroy the object from outside its workers and after other callers have stopped using it.
 */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavRuntime final
{
public:
	/** Returns nullptr when a limit of Config is not positive or the threads cannot be created. */
	[[nodiscard]] static TUniquePtr<FCustomNavRuntime> Create(const FCustomNavRuntimeConfig& Config);

	/** Shuts down if Shutdown was not called before. */
	~FCustomNavRuntime();

	FCustomNavRuntime(const FCustomNavRuntime&) = delete;
	FCustomNavRuntime& operator=(const FCustomNavRuntime&) = delete;

	/**
	 * Builds a region from scratch. Replaces the region with the same key; its unfinished build ends as Superseded.
	 * The geometry itself is checked by the builder when it bakes a tile the chunk reaches, so a malformed chunk is
	 * reported by the completion, and one that reaches no baked tile is not reported at all.
	 */
	[[nodiscard]] FCustomNavSubmitResult SubmitRegion(const FCustomNavRegionBuildRequest& Request);
	/**
	 * Rebuilds the tiles of a region that the change touches and reuses the others. An unfinished build of the region ends
	 * as Superseded and its tiles are carried over, as are those of a failed or cancelled build. A change that touches no
	 * tile of a finished region completes at once and leaves its mesh current.
	 */
	[[nodiscard]] FCustomNavSubmitResult SubmitUpdate(const FCustomNavRegionUpdateRequest& Request);
	/**
	 * Changes the tiles and the input geometry of a CallerDriven region in one step: sets and removes the input of tile
	 * coordinates, loads and unloads tiles, and publishes the result as one revision. Only resident tiles whose input
	 * changed and loaded tiles are baked; the others are reinstalled. An unfinished build of the region ends as Superseded
	 * and its baked tiles are carried over.
	 *
	 * Requests that touch the region at the same time compose: each applies its own change to the state the other left.
	 * A request that only unloads tiles or removes input is accepted even when the request or retained mesh limits are
	 * reached, so a caller can always shrink the runtime. A change that leaves the resident tiles as they are completes at
	 * once and keeps the mesh current when the region's last build succeeded and none is running; otherwise it replaces
	 * that build and the region is built again.
	 */
	[[nodiscard]] FCustomNavSubmitResult SubmitTileResidency(const FCustomNavTileResidencyRequest& Request);
	/**
	 * Removes a region. Its unfinished build ends as Cancelled, and queries submitted for it yield MeshUnavailable.
	 * Returns false if there is no such region.
	 */
	bool RemoveRegion(const FCustomNavRegionKey& Key);

	/**
	 * Queues a path query. Dequeue order is FIFO and each query takes the mesh current at dequeue.
	 * With multiple query workers, a later query can finish before an earlier one.
	 */
	[[nodiscard]] FCustomNavSubmitResult SubmitPath(const FCustomNavPathSubmission& Submission);
	/**
	 * Queues a point projection: the navmesh point nearest to Request.Point inside the search box, and its polygon.
	 * NoSurface means the mesh has no eligible surface in the box; MeshUnavailable means the region had no current mesh,
	 * or lost it before collection.
	 */
	[[nodiscard]] FCustomNavSubmitResult SubmitProjection(const FCustomNavProjectionSubmission& Submission);
	/**
	 * Queues a navmesh raycast from the start toward Request.End. Success tells whether the way is clear or where it meets
	 * a walkability boundary: a mesh edge, an unconnected tile seam or a polygon the area filter excludes. A start off the
	 * navmesh yields NoSurface; a start polygon of another revision, or one the filter excludes, yields InvalidStart.
	 */
	[[nodiscard]] FCustomNavSubmitResult SubmitRaycast(const FCustomNavRaycastSubmission& Submission);
	/**
	 * Queues a bounded reachability search: the polygons reachable from the start within MaxCost and their costs, across
	 * connected tiles. Reserves result memory for Limits.MaxPolygons while it waits. A search cut short by a limit is still
	 * Success and names the limit in Truncation.
	 */
	[[nodiscard]] FCustomNavSubmitResult SubmitReachability(const FCustomNavReachabilitySubmission& Submission);

	/**
	 * Ends an unfinished request as Cancelled; the result still has to be collected. Returns false if the request is
	 * finished or unknown. A region whose build was cancelled has no mesh until its next submission.
	 */
	bool Cancel(const FCustomNavRequestHandle& Handle);

	/**
	 * Appends finished builds to OutCompletions, releasing the lock between blocks of handles. Each looked-up handle that
	 * is still unfinished remains in InOutHandles. Collected and unknown handles (including query handles) are removed.
	 */
	void CollectBuilds(
		TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavBuildCompletion>& OutCompletions);
	/**
	 * Same for path submissions. Build handles and handles of other query kinds are unknown here; their results stay for
	 * their own collector. Freshness is checked when each result is extracted.
	 * The lock is released between blocks, so blocks can observe different revisions and an extracted path can become
	 * stale before this call returns. Compare its revision with GetCurrentMesh when consuming the path later.
	 */
	void CollectPaths(TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavPathCompletion>& OutCompletions);
	/** Same as CollectPaths, for projections. */
	void CollectProjections(
		TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavProjectionCompletion>& OutCompletions);
	/** Same as CollectPaths, for raycasts. */
	void CollectRaycasts(
		TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavRaycastCompletion>& OutCompletions);
	/** Same as CollectPaths, for reachability searches. */
	void CollectReachability(
		TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavReachabilityCompletion>& OutCompletions);

	/** The published mesh of a region, or nullptr while it has no current one. */
	[[nodiscard]] FCustomNavRegionMeshPtr GetCurrentMesh(const FCustomNavRegionKey& Key) const;
	[[nodiscard]] FCustomNavRuntimeStats GetStats() const;
#if WITH_DEV_AUTOMATION_TESTS
	[[nodiscard]] bool IsPathFinishedForTesting(const FCustomNavRequestHandle& Handle) const;
#endif

	/**
	 * Ends every unfinished request as Cancelled, removes the regions and asks all workers to stop. A running bake or
	 * search is cut short or finishes unpublished. Calls from outside navigation worker threads wait for all workers.
	 * Results can still be collected afterwards; submissions yield ShutDown.
	 */
	void Shutdown();

private:
	explicit FCustomNavRuntime(const FCustomNavRuntimeConfig& Config);

	[[nodiscard]] bool StartThreads();
	/** Wakes the thread when the submission gave it something to do. */
	static void WakeIfAccepted(const FCustomNavSubmitResult& Result, FCustomNavWorkerThread& Thread);
	/** Wakes the query workers when a query submission found them idle. */
	void WakeQueryWorkers(bool bNeedsWake) const;

	// Destroyed in reverse order: the threads end before the work they run and the state it uses.
	TUniquePtr<FCustomNavRuntimeState> State;
	TUniquePtr<FCustomNavBuildWork> BuildWork;
	TUniquePtr<FCustomNavWorkerThread> BuildThread;
	TArray<TUniquePtr<FCustomNavQueryWorker>> QueryWorkers;
	/** Only one thread may join the workers. */
	FCriticalSection ShutdownLock;
};
