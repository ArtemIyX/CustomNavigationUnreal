// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationBuildCompletion.h"
#include "Data/Struct/CustomNavigationPathCompletion.h"
#include "Data/Struct/CustomNavigationPathSubmission.h"
#include "Data/Struct/CustomNavigationRegionBuildRequest.h"
#include "Data/Struct/CustomNavigationRegionMesh.h"
#include "Data/Struct/CustomNavigationRegionUpdateRequest.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"
#include "Data/Struct/CustomNavigationRuntimeConfig.h"
#include "Data/Struct/CustomNavigationRuntimeStats.h"
#include "Data/Struct/CustomNavigationSubmitResult.h"
#include "HAL/CriticalSection.h"
#include "Templates/UniquePtr.h"

class FCustomNavBuildWork;
class FCustomNavQueryWork;
class FCustomNavRuntimeState;
class FCustomNavWorkerThread;

/**
 * Tiled navigation without a world: takes immutable geometry and path requests from any thread and returns results through
 * handles the caller polls. It needs no UWorld, no tick and no callback, and never touches the game thread.
 *
 * Two threads do the work and sleep while there is none. The builder bakes tiles and publishes meshes, the query worker
 * searches the published ones.
 *
 * Every accepted submission yields exactly one terminal result, which waits until it is collected. Until then it counts
 * against the limits of FCustomNavRuntimeConfig, and a submission over a limit is refused at once with QueueFull.
 *
 * Only current meshes are used. From the moment a region submission is accepted until its build succeeds the region has no
 * mesh, and a path found on an older revision is not returned any more, also when it was finished but not collected.
 *
 * Every method is thread-safe, except that the object must not be destroyed while another thread still calls it.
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
	 * Removes a region. Its unfinished build ends as Cancelled, and paths submitted for it yield MeshUnavailable.
	 * Returns false if there is no such region.
	 */
	bool RemoveRegion(const FCustomNavRegionKey& Key);

	/** Queues a path query. It runs on the mesh that is current when the query worker reaches it. */
	[[nodiscard]] FCustomNavSubmitResult SubmitPath(const FCustomNavPathSubmission& Submission);

	/**
	 * Ends an unfinished request as Cancelled; the result still has to be collected. Returns false if the request is
	 * finished or unknown. A region whose build was cancelled has no mesh until its next submission.
	 */
	bool Cancel(const FCustomNavRequestHandle& Handle);

	/**
	 * Moves the finished results of region submissions to the end of OutCompletions, without waiting for the builder.
	 * Handles that remain in InOutHandles are unfinished; collected and unknown ones are removed. Path handles are unknown
	 * here.
	 */
	void CollectBuilds(
		TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavBuildCompletion>& OutCompletions);
	/**
	 * Same for path submissions. Build handles are unknown here. A large array is looked up in blocks, so the query worker
	 * can go on meanwhile; a query that finishes during the call may be returned or remain for the next one.
	 */
	void CollectPaths(TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavPathCompletion>& OutCompletions);

	/** The published mesh of a region, or nullptr while it has no current one. */
	[[nodiscard]] FCustomNavRegionMeshPtr GetCurrentMesh(const FCustomNavRegionKey& Key) const;
	[[nodiscard]] FCustomNavRuntimeStats GetStats() const;

	/**
	 * Ends every unfinished request as Cancelled, removes the regions and waits for both threads to end. A running bake or
	 * search is cut short or finishes unpublished. Results can still be collected afterwards; submissions yield ShutDown.
	 */
	void Shutdown();

private:
	explicit FCustomNavRuntime(const FCustomNavRuntimeConfig& Config);

	[[nodiscard]] bool StartThreads();
	/** Wakes the thread when the submission gave it something to do. */
	static void WakeIfAccepted(const FCustomNavSubmitResult& Result, FCustomNavWorkerThread& Thread);

	// Destroyed in reverse order: the threads end before the work they run and the state it uses.
	TUniquePtr<FCustomNavRuntimeState> State;
	TUniquePtr<FCustomNavBuildWork> BuildWork;
	TUniquePtr<FCustomNavQueryWork> QueryWork;
	TUniquePtr<FCustomNavWorkerThread> BuildThread;
	TUniquePtr<FCustomNavWorkerThread> QueryThread;
	/** Only one thread may join the workers. */
	FCriticalSection ShutdownLock;
};
