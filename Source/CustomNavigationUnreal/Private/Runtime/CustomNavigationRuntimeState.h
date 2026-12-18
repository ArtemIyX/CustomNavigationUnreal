// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationCancellation.h"
#include "Data/Struct/CustomNavigationQueryRecord.h"
#include "Data/Struct/CustomNavigationReleasedData.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"
#include "Data/Struct/CustomNavigationRuntimeRegion.h"
#include "Data/Struct/CustomNavigationRuntimeStats.h"
#include "Data/Struct/CustomNavigationSubmitResult.h"
#include "HAL/CriticalSection.h"
#include "Runtime/CustomNavigationBuildTable.h"
#include "Runtime/CustomNavigationMemoryBudget.h"
#include "Runtime/CustomNavigationQueryTable.h"
#include <atomic>

class ICustomNavRuntimeProbe;
struct FCustomNavBuildCompletion;
struct FCustomNavBuildTurn;
struct FCustomNavPathCompletion;
struct FCustomNavPathSubmission;
struct FCustomNavProjectionCompletion;
struct FCustomNavProjectionSubmission;
struct FCustomNavQueryJob;
struct FCustomNavRaycastCompletion;
struct FCustomNavRaycastSubmission;
struct FCustomNavReachabilityCompletion;
struct FCustomNavReachabilitySubmission;
struct FCustomNavRegionBuildRequest;
struct FCustomNavRegionUpdateRequest;
struct FCustomNavRuntimeConfig;

/**
 * Everything the callers of FCustomNavRuntime and its workers share, behind one lock. The lock is only held to move
 * requests, results and pointers. Validation, dirty tile lookup, baking, assembly, searches and freeing large data
 * happen outside it.
 *
 * A region that waits for the builder is in BuildOrder. The builder takes it out for one turn and puts it back while its
 * build is unfinished. Submissions go to the back and the region being built to the front, so a region that is submitted
 * again and again cannot keep the others waiting.
 */
class FCustomNavRuntimeState
{
public:
	using FRequestId = FCustomNavRequestHandle::FId;
	using FInstanceId = uint64;
	using FRevision = uint64;
	using FByteCount = FCustomNavMemoryBudget::FByteCount;

	explicit FCustomNavRuntimeState(const FCustomNavRuntimeConfig& Config);

	FCustomNavRuntimeState(const FCustomNavRuntimeState&) = delete;
	FCustomNavRuntimeState& operator=(const FCustomNavRuntimeState&) = delete;

	// Callers of the runtime, any thread. FCustomNavRuntime documents them.
	[[nodiscard]] FCustomNavSubmitResult SubmitRegion(const FCustomNavRegionBuildRequest& Request);
	[[nodiscard]] FCustomNavSubmitResult SubmitUpdate(const FCustomNavRegionUpdateRequest& Request);
	[[nodiscard]] FCustomNavSubmitResult SubmitPath(const FCustomNavPathSubmission& Submission, bool& bOutNeedsWake);
	[[nodiscard]] FCustomNavSubmitResult SubmitProjection(
		const FCustomNavProjectionSubmission& Submission, bool& bOutNeedsWake);
	[[nodiscard]] FCustomNavSubmitResult SubmitRaycast(
		const FCustomNavRaycastSubmission& Submission, bool& bOutNeedsWake);
	[[nodiscard]] FCustomNavSubmitResult SubmitReachability(
		const FCustomNavReachabilitySubmission& Submission, bool& bOutNeedsWake);
	bool RemoveRegion(const FCustomNavRegionKey& Key);
	bool Cancel(const FCustomNavRequestHandle& Handle);
	void CollectBuilds(
		TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavBuildCompletion>& OutCompletions);
	void CollectPaths(TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavPathCompletion>& OutCompletions);
	void CollectProjections(
		TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavProjectionCompletion>& OutCompletions);
	void CollectRaycasts(
		TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavRaycastCompletion>& OutCompletions);
	void CollectReachability(
		TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavReachabilityCompletion>& OutCompletions);
	[[nodiscard]] FCustomNavRegionMeshPtr GetCurrentMesh(const FCustomNavRegionKey& Key) const;
	[[nodiscard]] FCustomNavRuntimeStats GetStats() const;
#if WITH_DEV_AUTOMATION_TESTS
	[[nodiscard]] bool IsPathFinishedForTesting(const FCustomNavRequestHandle& Handle) const;
#endif
	/** Ends every unfinished request as Cancelled, removes the regions and refuses later submissions. */
	void Close();

	// Builder thread
	/** Takes the next region that waits for the builder. Returns false when there is none. */
	[[nodiscard]] bool BeginBuildTurn(FCustomNavBuildTurn& OutTurn);
	/**
	 * Announces the bake of a tile, so a change of the tile can cancel it. Returns nullptr when the turn's build was
	 * replaced, cancelled or removed meanwhile.
	 */
	[[nodiscard]] TSharedPtr<FCustomNavCancellation, ESPMode::ThreadSafe> BeginBake(
		const FCustomNavBuildTurn& Turn, const FIntPoint& Coord);
	/** Gives up the geometry of a turn whose build is about to finish, so its memory is free when the caller hears of it. */
	void ReleaseGeometry(FCustomNavBuildTurn& Turn);
	/**
	 * Publishes the outcome of the turn's build and ends its request. Returns false, changing nothing, when the build was
	 * replaced, cancelled or removed meanwhile.
	 */
	[[nodiscard]] bool FinishBuild(const FCustomNavBuildTurn& Turn, const FCustomNavBuildOutcome& Outcome);
	void EndBuildTurn(const FCustomNavBuildTurn& Turn);

	// Query worker
	/** Takes the next query of any kind together with the mesh that is current now. Returns false when none waits. */
	[[nodiscard]] bool BeginQuery(int32 WorkerIndex, FCustomNavQueryJob& OutJob);
	[[nodiscard]] bool IsRunningQueryCancelled(int32 WorkerIndex) const;
	void FinishQuery(int32 WorkerIndex, FRequestId Id, FCustomNavQueryResult&& Result);

private:
	/** Handles that a collector looks up before it lets the workers take the lock. */
	static constexpr int32 CollectBlockSize = 256;

	[[nodiscard]] static FRequestId MakeRequestId();
	[[nodiscard]] bool IsClosed() const;
	[[nodiscard]] ECustomNavSubmitStatus CaptureUpdateGrid(const FCustomNavRegionUpdateRequest& Request,
		FCustomNavTileGrid& OutGrid, FRevision& OutGridRevision, FRevision& OutRevision);
	[[nodiscard]] FCustomNavGeometryLeasePtr PrepareGeometry(
		const TArray<FCustomNavGeometryChunkPtr>& Chunks, FByteCount Bytes) const;
	[[nodiscard]] static TSet<FIntPoint> FindDirtyTiles(
		const FCustomNavTileGrid& Grid, const TArray<FBox>& DirtyBounds);

	/** Adds a diagnostic and returns false when the geometry would not fit even into an empty budget. */
	[[nodiscard]] bool CanEverHold(FByteCount GeometryBytes, FCustomNavDiagnostics& Diagnostics) const;
	/** Validates a request of any query kind and queues it with room for its largest result. */
	template <typename TRequest>
	[[nodiscard]] FCustomNavSubmitResult SubmitTypedQuery(
		const TRequest& Request, uint64 CoordinateFrame, bool& bOutNeedsWake);
	/** Queues a query for its region in CoordinateFrame. Record holds the request and its reservation. */
	[[nodiscard]] FCustomNavSubmitResult SubmitQuery(
		FCustomNavQueryRecord& Record, uint64 CoordinateFrame, bool& bOutNeedsWake);
	/**
	 * Collects the finished queries of the completion's kind. Handles of other kinds and of builds are unknown here and
	 * removed, so their results stay for their own collector.
	 */
	template <typename TCompletion>
	void CollectQueries(TArray<FCustomNavRequestHandle>& InOutHandles, TArray<TCompletion>& OutCompletions);
	/**
	 * Collects the finished results of one block of handles, which starts at First. Its unfinished handles move down to
	 * InOutNumPending, behind those of the blocks before.
	 */
	template <typename TCompletion>
	[[nodiscard]] FByteCount CollectQueryBlock(int32 First, TArray<FCustomNavRequestHandle>& InOutHandles,
		int32& InOutNumPending, TArray<TCompletion>& OutCompletions);
	static void FinalizeCollectedHandles(
		TArray<FCustomNavRequestHandle>& InOutHandles, int32 NumPending, const TSet<FRequestId>& CollectedIds);

	void CollectBuildBlock(TArray<FCustomNavRequestHandle>& InOutHandles, int32 First, int32 End,
		int32& InOutNumPending, TArray<FCustomNavBuildCompletion>& OutCompletions);

	// The lock must be held for everything below.
	[[nodiscard]] FCustomNavRuntimeRegion* FindUpdateRegion(const FCustomNavRegionUpdateRequest& Request);
	[[nodiscard]] FCustomNavRuntimeRegion* FindInstance(const FCustomNavRegionKey& Key, FInstanceId InstanceId);
	/** The region of the turn, or nullptr when it does not work on the turn's build any more. */
	[[nodiscard]] FCustomNavRuntimeRegion* FindTurnRegion(const FCustomNavBuildTurn& Turn);
	[[nodiscard]] bool IsCurrent(const FCustomNavRegionKey& Key, FInstanceId InstanceId, FRevision Revision) const;
	[[nodiscard]] ECustomNavSubmitStatus CheckBuildAdmission(const FCustomNavRegionKey& Key) const;
	/** The region a submission builds: the existing one, or a new one when there is none in its coordinate frame. */
	[[nodiscard]] FCustomNavRuntimeRegion& PrepareRegion(
		const FCustomNavRegionBuildRequest& Request, FCustomNavReleasedData& Released);
	/** Replaces the region's unfinished build by a new one for its changed input and returns the id of its request. */
	FRequestId StartBuild(
		FCustomNavRuntimeRegion& Region, const FCustomNavGeometryLeasePtr& Geometry, FCustomNavReleasedData& Released);
	/** Accepts an update that changes no tile: it is finished at once and the mesh stays current. */
	FRequestId CompleteUnchanged(const FCustomNavRuntimeRegion& Region);
	/** Ends the request of the region's unfinished build, if there is one. */
	void ResolveBuild(
		FCustomNavRuntimeRegion& Region, ECustomNavBuildStatus Status, const FCustomNavDiagnostics& Diagnostics);
	static void CancelPreparation(const FCustomNavRuntimeRegion& Region);
	static void CancelBake(const FCustomNavRuntimeRegion& Region);
	void CancelBuild(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released);
	/** Removes a region. Its unfinished build ends with Status. */
	void DetachRegion(const FCustomNavRegionKey& Key, ECustomNavBuildStatus Status, FCustomNavReleasedData& Released);
	[[nodiscard]] FCustomNavBuildCompletion TakeBuild(const FCustomNavRequestHandle& Handle);
	/** Takes a finished query and turns a result whose mesh is no longer current into MeshUnavailable. */
	[[nodiscard]] FCustomNavQueryResult TakeQuery(const FCustomNavRequestHandle& Handle, FByteCount& OutReservedBytes);

	/** Shared by every runtime, so a handle of one means nothing to another. */
	static std::atomic<FRequestId> LastRequestId;

	mutable FCriticalSection Lock;
	TMap<FCustomNavRegionKey, FCustomNavRuntimeRegion> Regions;
	TArray<FCustomNavRegionKey> BuildOrder;
	FCustomNavBuildTable Builds;
	FCustomNavQueryTable Queries;
	const FCustomNavMemoryBudgetRef GeometryBudget;
	const int32 MaxRegions;
#if WITH_DEV_AUTOMATION_TESTS
	const TSharedPtr<ICustomNavRuntimeProbe, ESPMode::ThreadSafe> ProbeForTesting;
#endif
	FInstanceId LastInstanceId = 0;
	/** One counter for all regions, so a region that is removed and submitted again never repeats a revision. */
	FRevision LastRevision = 0;
	/** Lets callers refuse submissions before validating input or acquiring the runtime lock. */
	std::atomic<bool> bIsClosed{false};
};
