// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationPublicationVerdict.h"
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
#include "Data/Struct/CustomNavigationTileCompletion.h"
#include "Data/Struct/CustomNavigationTileGeometryRequest.h"
#include "Data/Struct/CustomNavigationTileLoadRequest.h"
#include "Data/Struct/CustomNavigationTileResolveRequest.h"
#include "Data/Struct/CustomNavigationTileResolveResult.h"
#include "Data/Struct/CustomNavigationTileState.h"
#include "Data/Struct/CustomNavigationTileUnloadRequest.h"
#include "Data/Struct/CustomNavigationTileUpdateRequest.h"
#include "Runtime/CustomNavigationRuntimeProbe.h"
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
	 *
	 * A Streaming region starts with every tile unloaded and completes at once as NoGeometry. Replacing a region ends its
	 * unfinished tile requests as Superseded and drops its loaded tiles and declared geometry.
	 */
	[[nodiscard]] FCustomNavSubmitResult SubmitRegion(const FCustomNavRegionBuildRequest& Request);
	/**
	 * Rebuilds the tiles of a region that the change touches and reuses the others. An unfinished build of the region ends
	 * as Superseded and its tiles are carried over, as are those of a failed or cancelled build. A change that touches no
	 * tile of a finished region completes at once and leaves its mesh current. CallerDriven and Streaming regions
	 * return InvalidInput: use their respective tile residency or tile lifecycle APIs.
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
	 * Loads one tile of a Streaming region and gives it a new generation. The builder bakes it from Request.Geometry alone,
	 * or from the geometry declared with SubmitTileGeometry when Request.Source says so, and publishes the region with
	 * every other loaded tile; tile changes that arrive before the publication join it.
	 *
	 * A tile that reads declared geometry needs a declaration, which may be an empty one, for every coordinate its input
	 * bounds reach: itself and the neighbours its border extends into. While one is missing the tile is loaded but not part
	 * of the navmesh, and its requests end as MissingInput. It is baked without another request once the last one arrives.
	 *
	 * A duplicate (the tile is loaded with the same InputRevision) is accepted with the tile's generation and bakes
	 * nothing: it completes at once while the region is published, otherwise with the next publication, which carries the
	 * tile too, or with the failure of that build. After a failed build a duplicate starts the build again, which bakes the
	 * failed tiles once more. A load of a loaded tile with another InputRevision is InvalidInput. A missing region or a
	 * key with another frame or grid revision is UnknownRegion. A non-streaming region or an out-of-grid coordinate is
	 * InvalidInput.
	 *
	 * Tile requests share MaxBuildRequests and MaxGeometryBytes with region submissions. The retained mesh limit also
	 * applies to loads and updates. A tile keeps its geometry for as long as it is loaded, and the caller may drop its
	 * own references as soon as the call returns.
	 */
	[[nodiscard]] FCustomNavSubmitResult SubmitTileLoad(const FCustomNavTileLoadRequest& Request);
	/**
	 * Replaces the input of a loaded tile and bakes it again. An unloaded tile is UnknownTile, another generation of the
	 * tile StaleRevision. The same InputRevision as the tile's current input is a duplicate, as for SubmitTileLoad.
	 */
	[[nodiscard]] FCustomNavSubmitResult SubmitTileUpdate(const FCustomNavTileUpdateRequest& Request);
	/**
	 * Removes a loaded tile, with its connections to its neighbours, from the region. A tile of the grid that is not loaded
	 * is accepted without touching the mesh: it completes at once as Success, with the current revision or zero while the
	 * region builds, unless an unfinished unload of the tile is waiting, which it then joins. Another generation of a
	 * loaded tile is StaleRevision.
	 */
	[[nodiscard]] FCustomNavSubmitResult SubmitTileUnload(const FCustomNavTileUnloadRequest& Request);
	/**
	 * Declares, replaces or withdraws the geometry of one tile coordinate of a Streaming region. That neither loads the
	 * tile nor unloads it: a neighbour is baked with the geometry of a tile that no query can see, and unloading a tile
	 * keeps its geometry. The runtime holds it, against MaxGeometryBytes, until it is replaced or withdrawn, the region is
	 * submitted again or removed, or the runtime shuts down. A withdrawn chunk is freed once no running bake reads it.
	 *
	 * Every loaded tile with ECustomNavTileInputSource::Registry that needs the coordinate, or that its old or new geometry
	 * reaches, is baked again, and the request ends like a tile request with the publication that carries them. After a
	 * withdrawal those that need the coordinate leave the navmesh. When no loaded tile is concerned, every such tile
	 * waits for other input too, or the coordinate is in the requested state already, the request completes at once as
	 * Success, with the current revision or zero while the region has none. That does not retry a failed build of the
	 * region; a tile load, a tile update or a real change does. A later change of the same coordinate ends an unfinished one as Superseded. Cancel only ends the
	 * request; the declaration stays.
	 *
	 * An ExpectedInputRevision that is not the coordinate's current one is StaleRevision. Unlike other submissions this one
	 * reads every vertex, to find the tiles the geometry reaches, on the calling thread but outside the lock; geometry that
	 * is not finite, or holds nothing at all, is InvalidInput. Collect the result with CollectTiles.
	 */
	[[nodiscard]] FCustomNavSubmitResult SubmitTileGeometry(const FCustomNavTileGeometryRequest& Request);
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
	 * finished or unknown. A region whose build was cancelled has no mesh until its next submission. A cancelled tile
	 * request withdraws its change once no duplicate waits for it: the tile returns to what the region's last finished
	 * build was for, which a failed build did not publish, and the region is built again.
	 */
	bool Cancel(const FCustomNavRequestHandle& Handle);

	/**
	 * Appends finished builds to OutCompletions, releasing the lock between blocks of handles. Each looked-up handle that
	 * is still unfinished remains in InOutHandles. Collected and unknown handles (including query and tile handles) are
	 * removed.
	 */
	void CollectBuilds(
		TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavBuildCompletion>& OutCompletions);
	/** Same as CollectBuilds, for tile requests. Region build handles are unknown here. */
	void CollectTiles(TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavTileCompletion>& OutCompletions);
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

	/**
	 * What queries see of a tile of a Streaming region and what is known about its geometry. Returns false, with a default
	 * state, when the key's region, frame or grid identity is unknown, the region is not streaming, or the tile is outside its grid.
	 */
	[[nodiscard]] bool GetTileState(const FCustomNavTileKey& Key, FCustomNavTileState& OutState) const;
	/** The published mesh of a region, or nullptr while it has no current one. */
	[[nodiscard]] FCustomNavRegionMeshPtr GetCurrentMesh(const FCustomNavRegionKey& Key) const;
	/**
	 * Finds the tile of a region that owns a point, loaded or not, in any region mode. Tiles own their minimum edges and
	 * not their maximum ones, and a point outside the grid is refused rather than moved to the nearest tile.
	 *
	 * The key stays bound to the region's coordinate frame and grid identity, including across runtime instances. Every
	 * accepted SubmitRegion invalidates the region's previous tile keys, even when the frame number is reused. An optional
	 * ExpectedGridRevision restricts lookup to the known grid; a mismatch is UnknownRegion. Without it, lookup uses the
	 * current grid in the requested frame.
	 */
	[[nodiscard]] FCustomNavTileResolveResult ResolveTile(const FCustomNavTileResolveRequest& Request) const;
	[[nodiscard]] FCustomNavRuntimeStats GetStats() const;
#if WITH_DEV_AUTOMATION_TESTS
	[[nodiscard]] bool IsPathFinishedForTesting(const FCustomNavRequestHandle& Handle) const;
	[[nodiscard]] static ICustomNavRuntimeProbe::FCandidatePtr DuplicateCandidateTileForTesting(
		const ICustomNavRuntimeProbe::FCandidatePtr& Candidate);
	[[nodiscard]] static ICustomNavRuntimeProbe::FCandidatePtr ReplaceCandidateTileForTesting(
		const ICustomNavRuntimeProbe::FCandidatePtr& Candidate,
		const ICustomNavRuntimeProbe::FCandidatePtr& OldCandidate);
	[[nodiscard]] static bool IsEmptyCandidateForTesting(const ICustomNavRuntimeProbe::FCandidatePtr& Candidate);
	/**
	 * Publishes a candidate of a caller-driven or streaming region once more, as if it belonged to the region's current
	 * build and revision, so only its grid and its tiles can refuse it. Current means it was published.
	 */
	[[nodiscard]] ECustomNavPublicationVerdict ReplayCandidateForTesting(
		const ICustomNavRuntimeProbe::FCandidatePtr& Candidate);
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
