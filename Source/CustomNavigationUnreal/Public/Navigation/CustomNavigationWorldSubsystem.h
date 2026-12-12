// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Containers/Ticker.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Navigation/CustomNavigationGeometryProvider.h"
#include "CustomNavigationWorldSubsystem.generated.h"

class FCustomNavPathQuery;
struct FCustomNavPathRequest;
struct FCustomNavPathResult;
struct FCustomNavBuildResult;
struct FCustomNavBuildToken;
struct FCustomNavCancellation;
struct FCustomNavBuildCompletionQueue;
struct FCustomNavBuildSnapshot;
struct FCustomNavCollectionStamp;
struct FCustomNavTileInput;
struct FCustomNavTileOutput;
class FCustomNavTiledRegion;

/**
 * Where build work runs. The default queues it on the dedicated "CustomNavBuild" FRunnable thread.
 * The work itself pushes its result into the world's completion queue; nothing is posted back to the game thread.
 * Tests replace it to hold a job and run it later deterministically.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavBuildExecutor
{
	TFunction<void(TUniqueFunction<void()>&& Work)> LaunchWorker;

	static TSharedRef<FCustomNavBuildExecutor, ESPMode::ThreadSafe> MakeDefault();
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnCustomNavRegionBuildFinished, const FCustomNavRegionKey& /*Key*/, const FCustomNavRegionStatus& /*Status*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnCustomNavRegionMeshInvalidated, const FCustomNavRegionKey& /*Key*/);

/**
 * Per-world coordinator of custom (Recast) navmesh builds. Separate from Unreal's own navigation system.
 *
 * Threading:
 *  - Every public function must be called on the game thread (checked).
 *  - Providers are invoked on the game thread during collection; the result is frozen into an immutable snapshot.
 *  - Only the snapshot goes to the build thread. It never touches the world, providers or any UObject.
 *  - The build thread pushes the result into this world's completion queue. The subsystem drains it on the game
 *    thread in its ticker, within a time budget (CustomNav.CompletionBudgetMs). A result is published only if the
 *    subsystem is not closing and the job's token (world lifetime, key, desired revision, request id) still matches.
 *    Otherwise it is discarded.
 *
 * Scheduling (see FCustomNavSchedulingPolicy): one active job per world. Requests and invalidations only mark a
 * region dirty. A dirty region starts once it has been quiet for DebounceSeconds, or MaxLatencySeconds after its
 * first unbuilt change, whichever comes first; among due regions the oldest queued goes first. At most
 * MaxPendingRegions wait in the pending queue, the rest are Deferred in FIFO order and promoted when room frees.
 * Each region is tried at most once per scheduler pass; one invalidated during its own collection waits for the next.
 * Scheduling calls made from inside a provider's CollectGeometry are ignored (the outer pass continues).
 *
 * World origin rebasing: on FCoreDelegates::PostWorldOriginOffset for this world, region bounds are shifted, published
 * meshes (old frame) are dropped, running builds are cancelled and every region rebuilds.
 * The ticker runs only while there is pending work, a running job or an undrained result.
 *
 * Tiled regions (FCustomNavBuildSettings::bBuildTiles): the region is a grid of tiles in one Detour navmesh. A geometry
 * change marks dirty only the tiles whose padded input bounds it touches and cancels only a running job of such a tile.
 * The dirty tiles are collected and baked one job at a time, normally one tile per scheduler pass, and their results
 * are staged. Once every dirty tile has a current result, the navmesh is assembled on the game thread from the staged
 * tiles and the cached tiles of the last publication, and published with its revision in one step.
 * Tiles that keep changing are baked last. If changes keep dropping results until the region has gone MaxLatencySeconds
 * without an update, the tiles that are still missing are collected together, in one pass, and the batch is frozen:
 * further changes wait for the next batch, and the frozen one is published as stale (see bPublishStaleUnderChurn).
 * A failed tile or assembly discards the staged batch and keeps the last published mesh. Changes of any other input
 * (bounds, settings, providers, world origin) rebuild every tile.
 */
UCLASS()
class CUSTOMNAVIGATIONUNREAL_API UCustomNavigationWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UCustomNavigationWorldSubsystem* Get(const UWorld* World);

	// UWorldSubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// --- Providers ---

	/**
	 * Registers a geometry provider for this world. Higher Priority is collected first and wins source-key conflicts.
	 * The subsystem keeps a shared reference until UnregisterGeometryProvider or world teardown.
	 * Invalidates all regions.
	 */
	FCustomNavGeometryProviderHandle RegisterGeometryProvider(TSharedRef<ICustomNavGeometryProvider> Provider, int32 Priority = 0);
	/** Unregisters a provider. Invalidates all regions. Unknown handles are ignored. */
	void UnregisterGeometryProvider(FCustomNavGeometryProviderHandle Handle);
	int32 NumGeometryProviders() const { return Providers.Num(); }

	// --- Invalidation ---

	/** Marks every region intersecting Bounds dirty. For a move pass both old and new bounds (call twice). */
	void InvalidateGeometry(const FBox& Bounds);
	/** Marks every region dirty. */
	void InvalidateAll();

	// --- Builds ---

	/**
	 * Requests a build of a region. If an identical request (same key, bounds and settings) is already ready or in
	 * progress, nothing new is started: compatible consumers share one build and one result.
	 * @return the desired revision the caller can wait for (status.PublishedRevision >= it), 0 if rejected.
	 */
	uint64 RequestRegionBuild(const FCustomNavRegionRequest& Request);
	/** Forgets a region and its published mesh. A running job for it is cancelled and its result discarded. */
	void RemoveRegion(const FCustomNavRegionKey& Key);

	FCustomNavRegionStatus GetRegionStatus(const FCustomNavRegionKey& Key) const;
	bool HasRegion(const FCustomNavRegionKey& Key) const { return Regions.Contains(Key); }
	TArray<FCustomNavRegionKey> GetRegionKeys() const;

	/**
	 * Published immutable mesh. By default only a current mesh is returned; pass bAllowStale = true to also get the
	 * last good mesh while a rebuild is pending or after a failure (check status.bPublishedIsStale).
	 */
	FCustomNavRegionMeshPtr GetPublishedRegion(const FCustomNavRegionKey& Key, bool bAllowStale = false) const;

	// --- Path queries ---

	/**
	 * Finds a route on the current navmesh of Request.Key (region and agent profile), synchronously.
	 * Only a mesh built for the region's desired revision is searched: before the first publication, while a
	 * replacement is pending, after a failed rebuild, after the region was removed and after the world origin moved
	 * the result is MeshUnavailable. Result.Revision names the searched mesh. Cost grows with Request.Limits.
	 */
	[[nodiscard]] FCustomNavPathResult FindPath(const FCustomNavPathRequest& Request) const;

	/** Starts due pending builds now instead of waiting for the ticker (debounce still applies). Normally not needed. */
	void FlushPendingBuilds();

	/**
	 * Applies finished builds from the completion queue now instead of waiting for the ticker.
	 * Stops once BudgetSeconds has been spent (negative = no limit), but always applies at least one result.
	 * @return how many results were taken from the queue (published or discarded).
	 */
	int32 ProcessCompletedBuilds(double BudgetSeconds = -1.0);

	bool IsBuildRunning() const { return ActiveRequestId != 0; }
	bool IsClosing() const { return bClosing; }

	/** Takes effect for the next scheduling decision. Values are clamped to >= 0. */
	void SetSchedulingPolicy(const FCustomNavSchedulingPolicy& InPolicy);
	const FCustomNavSchedulingPolicy& GetSchedulingPolicy() const { return Policy; }
	int32 NumPendingRegions() const { return PendingQueue.Num(); }
	/**
	 * Moves the subsystem into a shifted world frame (Offset = old origin - new origin, what UWorld adds to positions).
	 * Called automatically when this world's origin moves; public for worlds that rebase by other means.
	 */
	void ApplyWorldOriginShift(const FVector& Offset);
	uint64 GetOriginGeneration() const { return OriginGeneration; }
	int32 NumDeferredRegions() const { return DeferredQueue.Num(); }

	/** Fired on the game thread after a build of the region finished (published, failed or rejected). Not fired for discarded completions. */
	FOnCustomNavRegionBuildFinished OnRegionBuildFinished;
	/** Fired on the game thread after a queryable mesh becomes unavailable. */
	FOnCustomNavRegionMeshInvalidated OnRegionMeshInvalidated;

	// --- Test hooks ---

	void SetBuildExecutorForTesting(TSharedPtr<FCustomNavBuildExecutor, ESPMode::ThreadSafe> InExecutor);
	/** Disables the automatic ticker so tests decide when FlushPendingBuilds runs. */
	void SetAutoScheduleForTesting(bool bEnabled) { bAutoSchedule = bEnabled; }
	/** Replaces FPlatformTime::Seconds for debounce and latency decisions. Pass nullptr to restore it. */
	void SetClockForTesting(TFunction<double()> InClock) { Clock = MoveTemp(InClock); }
	uint64 GetWorldLifetimeId() const { return WorldLifetimeId; }
	int32 GetLaunchedJobCount() const { return LaunchedJobCount; }

private:
	struct FProviderEntry
	{
		FCustomNavGeometryProviderHandle Handle;
		TSharedPtr<ICustomNavGeometryProvider> Provider;
		int32 Priority = 0;
		uint64 RegistrationOrder = 0;
	};

	struct FRegionRecord
	{
		FCustomNavRegionKey Key;
		/** Unique per record; a region removed and requested again under the same key gets a new one. */
		uint64 InstanceId = 0;
		/** Bumped by every change of the build inputs other than provider geometry (providers, bounds, settings, origin). */
		uint64 InputGeneration = 0;
		/** InputGeneration the running job was collected with. */
		uint64 RunningInputGeneration = 0;
		FBox WorldBounds = FBox(ForceInit);
		FCustomNavBuildSettings Settings;
		uint64 DesiredRevision = 0;
		uint64 PublishedRevision = 0;
		bool bPending = false;
		/** In DeferredQueue instead of PendingQueue. */
		bool bDeferred = false;
		/** Clock time of the first change since the region last left the pending state. */
		double FirstDirtyTime = 0.0;
		/** Clock time of the latest change. */
		double LastDirtyTime = 0.0;
		/** Clock time of the oldest change not reflected in any published mesh or final outcome. Unset when up to date. */
		TOptional<double> OldestUnpublishedChangeTime;
		uint64 RunningRequestId = 0;
		double RunningDispatchTime = 0.0;
		/**
		 * The running job is past the starvation threshold: new geometry changes do not cancel it, and it may publish as
		 * stale. Cleared (and the job cancelled) by any change of the build's other inputs.
		 */
		bool bRunningProtected = false;
		bool bRunningDynamicUnsupported = false;
		bool bPublishedDynamicUnsupported = false;
		TSharedPtr<FCustomNavCancellation, ESPMode::ThreadSafe> RunningCancellation;
		ECustomNavBuildStatus LastOutcome = ECustomNavBuildStatus::None;
		uint64 LastOutcomeRevision = 0;
		FCustomNavDiagnostics LastDiagnostics;
		/** Collection/validation diagnostics of the running job, merged with the worker's on completion. */
		FCustomNavDiagnostics RunningCollectDiagnostics;
		FCustomNavRegionMeshPtr Published;
		int32 DiscardedCompletions = 0;
		/** Tile state of a tiled region (Settings.bBuildTiles), otherwise null. */
		TSharedPtr<FCustomNavTiledRegion> Tiles;
	};

	/** Geometry: only provider output changed. Inputs: providers, bounds, settings or the world frame changed. */
	enum class EDirtyReason : uint8
	{
		Geometry,
		Inputs
	};

	bool TickScheduler(float DeltaTime);
	void EnsureTicker();
	bool HasUndrainedResults() const;
	void OnBuildCompleted(FCustomNavBuildResult&& Result);
	void MarkDirty(FRegionRecord& Record, EDirtyReason Reason = EDirtyReason::Geometry);
	[[nodiscard]] static bool HasCurrentPathMesh(const FRegionRecord& Record);
	/** True if a geometry change inside Bounds can change the region's mesh. */
	[[nodiscard]] static bool IsAffectedBy(const FRegionRecord& Record, const FBox& Bounds);
	void NotifyMeshInvalidated(FCustomNavRegionKey Key);
	void InvalidateAllInternal(EDirtyReason Reason);
	void OnWorldOriginShifted(UWorld* InWorld, FIntVector OldOrigin, FIntVector NewOrigin);
	void EnqueuePending(const FCustomNavRegionKey& Key);
	void PromoteDeferred();
	double Now() const;
	bool IsDue(const FRegionRecord& Record, double Time) const;
	bool IsStarving(const FRegionRecord& Record, double Time) const;
	/** A tiled region's batch that must go on although its geometry keeps changing. */
	[[nodiscard]] bool IsTileBatchDue(const FRegionRecord& Record, double Time) const;
	/**
	 * Collects, validates and dispatches one region. Returns true if a job was launched.
	 * Takes the key, not a record reference: providers run inside and may re-enter the subsystem.
	 */
	bool TryStartBuild(const FCustomNavRegionKey& Key);
	/** Runs every provider for Request. Returns false when a provider failed or providers disagreed about a source. */
	[[nodiscard]] bool CollectGeometry(const FCustomNavGeometryRequest& Request, FCustomNavGeometryCollector& Collector,
		FCustomNavDiagnostics& Diagnostics, bool& bOutDynamicUnsupported);
	[[nodiscard]] FCustomNavCollectionStamp MakeCollectionStamp(const FRegionRecord& Record) const;
	/** The stamped region after collection, or nullptr when the collection no longer belongs to its current state. */
	[[nodiscard]] FRegionRecord* FindCollectedRecord(
		const FCustomNavCollectionStamp& Stamp, FCustomNavDiagnostics& Diagnostics);
	[[nodiscard]] FCustomNavBuildToken MakeToken(const FCustomNavCollectionStamp& Stamp);
	/** Hands the snapshot to the worker as the region's running job. */
	void DispatchBuild(FRegionRecord& Record, const TSharedRef<FCustomNavBuildSnapshot, ESPMode::ThreadSafe>& Snapshot,
		FCustomNavDiagnostics&& CollectDiagnostics, bool bDynamicUnsupported);
	void FinishWithoutWorker(FRegionRecord& Record, ECustomNavBuildStatus Status, FCustomNavDiagnostics&& Diagnostics);

	// --- Tiled regions (CustomNavigationWorldSubsystemTiles.cpp, CustomNavigationWorldSubsystemTilePublish.cpp) ---

	/** Creates, resets or drops the tile state after a change of the region's inputs; every tile becomes dirty. */
	void ResetTiles(FRegionRecord& Record);
	/** Marks tiles dirty at the region's desired revision and cancels a running job of one of them. Call after MarkDirty. */
	void MarkTilesDirty(FRegionRecord& Record, const TArray<FIntPoint>& Coords);
	/** Identical request after a failure: rebakes the failed batch's tiles, or every tile when none is left dirty. */
	uint64 RetryTiles(FRegionRecord& Record);
	/** Collects and dispatches the next dirty tile, or publishes when every dirty tile has a result. */
	bool TryStartTileBuild(const FCustomNavRegionKey& Key);
	/**
	 * Collects and validates one tile. False if the batch cannot use the result: the batch has failed, or the region
	 * changed meanwhile and is queued again. Providers run inside, so every record reference is invalid afterwards.
	 */
	[[nodiscard]] bool CollectTile(
		const FCustomNavRegionKey& Key, const FIntPoint& Coord, FCustomNavTileInput& OutInput);
	/** Stages an empty tile or hands the tile's snapshot to the worker. Returns true if a job was launched. */
	bool DispatchTile(FRegionRecord& Record, const FCustomNavTileInput& Input);
	/** The region has waited too long, and changes have interrupted every tile its batch still misses. */
	[[nodiscard]] bool ShouldFreezeTiles(const FRegionRecord& Record) const;
	/** Collects every missing tile now, freezes the batch at this revision and dispatches its first tile. */
	bool FreezeTiles(const FCustomNavRegionKey& Key);
	/** Dispatches the next tile of the frozen batch, or publishes when none is left. Returns true if a job was launched. */
	bool StartFrozenTile(FRegionRecord& Record);
	void OnTileBuildCompleted(FRegionRecord& Record, FCustomNavBuildResult&& Result);
	/** Clears the running job of the region and returns the partly filled result of its tile; null if no longer tiled. */
	TSharedPtr<FCustomNavTileOutput, ESPMode::ThreadSafe> TakeRunningTile(FRegionRecord& Record);
	/** After a tile was staged: queues the next dirty tile, or publishes the batch when it is complete. */
	void AdvanceTiles(FRegionRecord& Record);
	/** Assembles and publishes the complete batch. May broadcast: Record must not be used afterwards. */
	void PublishTiles(FRegionRecord& Record);
	void PublishTileMesh(
		FRegionRecord& Record, const FCustomNavRegionMeshPtr& Mesh, FCustomNavDiagnostics&& Diagnostics);
	/** Queues the changes a frozen batch does not contain. Call before the batch ends. */
	void RequeueLaterChanges(FRegionRecord& Record);
	/** Discards the staged batch and reports the failed tile. May broadcast: Record must not be used afterwards. */
	void FailTileBatch(FRegionRecord& Record, const FIntPoint& Coord, ECustomNavBuildStatus Status,
		FCustomNavDiagnostics&& Diagnostics);
	FCustomNavRegionStatus MakeStatus(const FRegionRecord& Record) const;
	/** Current published mesh of the region if FindPath may search it, otherwise nullptr. */
	FCustomNavRegionMeshPtr FindQueryableMesh(const FCustomNavRegionKey& Key) const;
	ECustomNavRegionState ComputeState(const FRegionRecord& Record) const;

	TArray<FProviderEntry> Providers;
	TMap<FCustomNavRegionKey, FRegionRecord> Regions;
	TArray<FCustomNavRegionKey> PendingQueue;
	/** Overflow of PendingQueue when it is full, FIFO. Each region at most once, so bounded by the region count. */
	TArray<FCustomNavRegionKey> DeferredQueue;
	FCustomNavSchedulingPolicy Policy;
	TFunction<double()> Clock;

	TSharedPtr<FCustomNavBuildExecutor, ESPMode::ThreadSafe> Executor;
	/** Shared with running jobs; dropped in Deinitialize so late results go nowhere. */
	TSharedPtr<FCustomNavBuildCompletionQueue, ESPMode::ThreadSafe> Completions;
	FTSTicker::FDelegateHandle TickerHandle;
	FDelegateHandle OriginShiftHandle;
	/** Detour query scratch state reused by FindPath on the game thread; not part of the subsystem's logical state. */
	TSharedPtr<FCustomNavPathQuery> PathQuery;

	uint64 WorldLifetimeId = 0;
	uint64 NextProviderId = 1;
	uint64 NextRequestId = 1;
	uint64 NextRegionInstanceId = 1;
	uint64 OriginGeneration = 0;
	uint64 RegistryGeneration = 0;
	uint64 ActiveRequestId = 0;
	FCustomNavRegionKey ActiveKey;
	int32 LaunchedJobCount = 0;
	bool bClosing = false;
	/**
	 * True for the whole FlushPendingBuilds call, provider callbacks and failure broadcasts included. Nested calls return
	 * at once; whatever they wanted to start waits for the next scheduler pass.
	 */
	bool bFlushing = false;
	bool bAutoSchedule = true;
};
