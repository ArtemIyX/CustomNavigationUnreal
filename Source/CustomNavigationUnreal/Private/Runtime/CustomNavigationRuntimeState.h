// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationPublicationVerdict.h"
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
#include "Runtime/CustomNavigationRetainedMeshes.h"
#include <atomic>

class ICustomNavRuntimeProbe;
enum class ECustomNavTileGeometryOperation : uint8;
struct FCustomNavBuildCompletion;
struct FCustomNavBuildTurn;
struct FCustomNavGeometryDecision;
struct FCustomNavPathCompletion;
struct FCustomNavPathSubmission;
struct FCustomNavProjectionCompletion;
struct FCustomNavProjectionSubmission;
struct FCustomNavPublicationCandidate;
struct FCustomNavQueryJob;
struct FCustomNavRaycastCompletion;
struct FCustomNavRaycastSubmission;
struct FCustomNavReachabilityCompletion;
struct FCustomNavReachabilitySubmission;
struct FCustomNavRegionBuildRequest;
struct FCustomNavRegionUpdateRequest;
struct FCustomNavResidencyCapture;
struct FCustomNavResidencyChange;
struct FCustomNavRuntimeConfig;
struct FCustomNavTileResidencyRequest;
struct FCustomNavTileAdmission;
struct FCustomNavTileCompletion;
struct FCustomNavTileDecision;
struct FCustomNavTileGeometryRequest;
struct FCustomNavTileKey;
struct FCustomNavTileLoadRequest;
struct FCustomNavTileOutput;
struct FCustomNavTileResolveRequest;
struct FCustomNavTileResolveResult;
struct FCustomNavTileState;
struct FCustomNavTileUnloadRequest;
struct FCustomNavTileUpdateRequest;

/**
 * Everything the callers of FCustomNavRuntime and its workers share, behind one lock. The lock is only held to move
 * requests, results and pointers. Validation, dirty tile lookup, baking, assembly, searches and freeing large data
 * happen outside it. Only the last check of a finished build is made under it, so no change can come between the check
 * and the publication.
 *
 * A region that waits for the builder is in BuildOrder. The builder takes it out for one turn and puts it back while its
 * build is unfinished. Submissions go to the back and the region being built to the front, so a region that is submitted
 * again and again cannot keep the others waiting.
 *
 * A tile request of a streaming region changes what its tile is asked to be and replaces the region's unfinished build
 * by one for the new revision, without ending the other requests of the region: they all wait for the build that
 * publishes them, which ends each of them once.
 *
 * The declared geometry of a streaming region is separate from its tiles: a geometry request changes the registry of the
 * region and hands every loaded tile that reads the change to the builder. A tile whose input is incomplete stays loaded
 * here but is unloaded for the builder until the input arrives.
 */
class FCustomNavRuntimeState
{
public:
	using FRequestId = FCustomNavRequestHandle::FId;
	using FInstanceId = uint64;
	using FRevision = uint64;
	using FGeneration = uint64;
	using FByteCount = FCustomNavMemoryBudget::FByteCount;

	/** Revision of a finished tile request that no publication carries. */
	static constexpr FRevision UnpublishedRevision = 0;

	explicit FCustomNavRuntimeState(const FCustomNavRuntimeConfig& Config);

	FCustomNavRuntimeState(const FCustomNavRuntimeState&) = delete;
	FCustomNavRuntimeState& operator=(const FCustomNavRuntimeState&) = delete;

	// Callers of the runtime, any thread. FCustomNavRuntime documents them.
	[[nodiscard]] FCustomNavSubmitResult SubmitRegion(const FCustomNavRegionBuildRequest& Request);
	[[nodiscard]] FCustomNavSubmitResult SubmitUpdate(const FCustomNavRegionUpdateRequest& Request);
	[[nodiscard]] FCustomNavSubmitResult SubmitTileResidency(const FCustomNavTileResidencyRequest& Request);
	[[nodiscard]] FCustomNavSubmitResult SubmitTileLoad(const FCustomNavTileLoadRequest& Request);
	[[nodiscard]] FCustomNavSubmitResult SubmitTileUpdate(const FCustomNavTileUpdateRequest& Request);
	[[nodiscard]] FCustomNavSubmitResult SubmitTileUnload(const FCustomNavTileUnloadRequest& Request);
	[[nodiscard]] FCustomNavSubmitResult SubmitTileGeometry(const FCustomNavTileGeometryRequest& Request);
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
	void CollectTiles(TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavTileCompletion>& OutCompletions);
	void CollectPaths(TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavPathCompletion>& OutCompletions);
	void CollectProjections(
		TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavProjectionCompletion>& OutCompletions);
	void CollectRaycasts(
		TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavRaycastCompletion>& OutCompletions);
	void CollectReachability(
		TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavReachabilityCompletion>& OutCompletions);
	[[nodiscard]] FCustomNavRegionMeshPtr GetCurrentMesh(const FCustomNavRegionKey& Key) const;
	[[nodiscard]] FCustomNavTileResolveResult ResolveTile(const FCustomNavTileResolveRequest& Request) const;
	[[nodiscard]] bool GetTileState(const FCustomNavTileKey& Key, FCustomNavTileState& OutState) const;
	[[nodiscard]] FCustomNavRuntimeStats GetStats() const;
#if WITH_DEV_AUTOMATION_TESTS
	[[nodiscard]] bool IsPathFinishedForTesting(const FCustomNavRequestHandle& Handle) const;
	[[nodiscard]] ECustomNavPublicationVerdict ReplayCandidateForTesting(
		const FCustomNavPublicationCandidate& Candidate);
#endif
	/** Ends every unfinished request as Cancelled, removes the regions and refuses later submissions. */
	void Close();

	// Builder thread
	/** Takes the next region that waits for the builder. Returns false when there is none. */
	[[nodiscard]] bool BeginBuildTurn(FCustomNavBuildTurn& OutTurn);
	/**
	 * Announces the bake of a frozen tile, so a change of the tile can cancel it. Returns nullptr when the turn's build was
	 * replaced, cancelled or removed meanwhile, or the tile is not what the region wants.
	 */
	[[nodiscard]] TSharedPtr<FCustomNavCancellation, ESPMode::ThreadSafe> BeginBake(
		const FCustomNavBuildTurn& Turn, const FCustomNavTileOutput& Tile);
	/**
	 * The baked tile still is what the region wants. A build that replaced the turn's one reuses it then, unless the grid
	 * was replaced too.
	 */
	[[nodiscard]] bool CanStage(const FCustomNavBuildTurn& Turn, const FCustomNavTileOutput& Tile);
	/** Gives up the geometry of a turn whose build is about to finish, so its memory is free when the caller hears of it. */
	void ReleaseGeometry(FCustomNavBuildTurn& Turn);
	/**
	 * Publishes the outcome of the turn's build and ends its requests, in one step with the check that everything it was
	 * made from is current. Returns false, publishing nothing and ending no request, when the build was replaced, cancelled
	 * or removed meanwhile, or the candidate is stale.
	 */
	[[nodiscard]] bool FinishBuild(const FCustomNavBuildTurn& Turn, const FCustomNavPublicationCandidate& Candidate);
	/** @param TileCacheBytes Tile data the region's builder keeps after the turn. */
	void EndBuildTurn(const FCustomNavBuildTurn& Turn, int64 TileCacheBytes);

	// Query worker
	/** Takes the next query of any kind together with the mesh that is current now. Returns false when none waits. */
	[[nodiscard]] bool BeginQuery(int32 WorkerIndex, FCustomNavQueryJob& OutJob);
	[[nodiscard]] bool IsRunningQueryCancelled(int32 WorkerIndex) const;
	void FinishQuery(int32 WorkerIndex, FRequestId Id, FCustomNavQueryResult&& Result);

private:
	/** Handles that a collector looks up before it lets the workers take the lock. */
	static constexpr int32 CollectBlockSize = 256;

	[[nodiscard]] static FRequestId MakeRequestId();
	/** Reports the bug behind a RestartBuilder. Not under the lock, because collecting a call stack is slow. */
	static void ReportStaleResult(const FCustomNavBuildTurn& Turn, ECustomNavPublicationVerdict Verdict);
	[[nodiscard]] bool IsClosed() const;
	[[nodiscard]] ECustomNavSubmitStatus CaptureUpdateGrid(const FCustomNavRegionUpdateRequest& Request,
		FCustomNavTileGrid& OutGrid, FRevision& OutGridRevision, FRevision& OutRevision,
		FCustomNavDiagnostics& Diagnostics);
	[[nodiscard]] FCustomNavGeometryLeasePtr PrepareGeometry(
		const TArray<FCustomNavGeometryChunkPtr>& Chunks, FByteCount Bytes) const;
	[[nodiscard]] static TSet<FIntPoint> FindDirtyTiles(
		const FCustomNavTileGrid& Grid, const TArray<FBox>& DirtyBounds);
	/** Admission of a tile request of any kind: decides, reserves its input outside the lock and decides again. */
	[[nodiscard]] FCustomNavSubmitResult SubmitTile(const FCustomNavTileAdmission& Request);
	/** Returns false when the input would not fit even into an empty budget; a null lease means the budget is full now. */
	[[nodiscard]] bool PrepareTileGeometry(const FCustomNavTileAdmission& Request, FCustomNavTileDecision& OutDecision,
		FCustomNavDiagnostics& Diagnostics) const;

	// Declared tile geometry, CustomNavigationRuntimeStateGeometry.cpp
	/**
	 * Decides under the lock and applies what is accepted. Returns false when the request is acceptable but its geometry
	 * has to be reserved first.
	 */
	[[nodiscard]] bool TryAcceptGeometry(const FCustomNavTileGeometryRequest& Request, bool bIsPrepared,
		FCustomNavGeometryDecision& InOutDecision, FCustomNavSubmitResult& OutResult);
	/** Measures and reserves the geometry; a null lease means the budget is full now. Returns false for invalid input. */
	[[nodiscard]] bool PrepareContribution(const FCustomNavTileGeometryRequest& Request,
		FCustomNavTileContribution& OutContribution, FCustomNavDiagnostics& Diagnostics) const;
	[[nodiscard]] static ECustomNavTileGeometryState GetDeclaredState(ECustomNavTileGeometryOperation Operation);

	// Tile residency, CustomNavigationRuntimeStateResidency.cpp
	/**
	 * Validates the request and captures its region. Returns false with the final Result when it is refused; then the
	 * request must not go on.
	 */
	[[nodiscard]] bool AdmitResidency(const FCustomNavTileResidencyRequest& Request,
		FCustomNavResidencyCapture& OutCapture, FCustomNavSubmitResult& Result);
	[[nodiscard]] ECustomNavSubmitStatus CaptureResidency(
		const FCustomNavTileResidencyRequest& Request, FCustomNavResidencyCapture& OutCapture);
	/** One lease per entry of Request.SetGeometry; false, with none, when the geometry budget has no room. */
	[[nodiscard]] bool PrepareTileGeometry(
		const FCustomNavTileResidencyRequest& Request, TArray<FCustomNavGeometryLeasePtr>& OutLeases) const;
	[[nodiscard]] static FByteCount ComputeTileGeometryBytes(const FCustomNavTileResidencyRequest& Request);
	/**
	 * Applies a planned change, or refuses it in Result. Returns false, refreshing InOutCapture, when another submission
	 * changed the region's tiles meanwhile, so the change has to be planned again.
	 */
	[[nodiscard]] bool TryApplyResidency(const FCustomNavTileResidencyRequest& Request,
		FCustomNavResidencyChange& Change, FCustomNavResidencyCapture& InOutCapture, FCustomNavSubmitResult& Result);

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

	/** Collects the records of the completion's kind: region submissions or tile requests. */
	template <typename TCompletion>
	void CollectRecords(TArray<FCustomNavRequestHandle>& InOutHandles, TArray<TCompletion>& OutCompletions);
	template <typename TCompletion>
	void CollectRecordBlock(TArray<FCustomNavRequestHandle>& InOutHandles, int32 First, int32 End,
		int32& InOutNumPending, TArray<TCompletion>& OutCompletions);

	// The lock must be held for everything below.
	[[nodiscard]] FCustomNavRuntimeRegion* FindUpdateRegion(const FCustomNavRegionUpdateRequest& Request);
	[[nodiscard]] FCustomNavRuntimeRegion* FindInstance(const FCustomNavRegionKey& Key, FInstanceId InstanceId);
	/** The region of the turn, or nullptr when it does not work on the turn's build any more. */
	[[nodiscard]] FCustomNavRuntimeRegion* FindTurnRegion(const FCustomNavBuildTurn& Turn);
	/** Checks the candidate against the region and, when it is current, makes its outcome the region's. */
	[[nodiscard]] ECustomNavPublicationVerdict TryPublish(FCustomNavRuntimeRegion& Region,
		const FCustomNavPublicationCandidate& Candidate, FCustomNavReleasedData& Released);
	/**
	 * The builder made something for the region's current build that the region does not want, which is a runtime bug. Its
	 * tiles start over from what the region wants, and the build and its requests go on.
	 */
	void RestartBuilder(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released);
	[[nodiscard]] bool IsCurrent(const FCustomNavRegionKey& Key, FInstanceId InstanceId, FRevision Revision) const;
	[[nodiscard]] ECustomNavSubmitStatus CheckBuildAdmission(const FCustomNavRegionKey& Key);
	[[nodiscard]] FCustomNavRuntimeRegion* FindResidencyRegion(const FCustomNavTileResidencyRequest& Request);
	/** Limits of a residency change; a change that only frees resources passes all of them. */
	[[nodiscard]] ECustomNavSubmitStatus CheckResidencyAdmission(const FCustomNavResidencyChange& Change);
	/** Applies an admitted change and returns the id of its request. */
	FRequestId ApplyResidency(
		FCustomNavRuntimeRegion& Region, FCustomNavResidencyChange& Change, FCustomNavReleasedData& Released);
	/** Hands the tiles a change loads, unloads or dirties to the builder and starts the build that publishes them. */
	FRequestId StartResidencyBuild(FCustomNavRuntimeRegion& Region, const FCustomNavResidencyChange& Change,
		FRevision Revision, FCustomNavReleasedData& Released);
	/** Forgets the tiles and input of a region that starts over or goes away. */
	void ResetResidency(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released);
	/** The region a submission builds: the existing one, or a new one when there is none in its coordinate frame. */
	[[nodiscard]] FCustomNavRuntimeRegion& PrepareRegion(
		const FCustomNavRegionBuildRequest& Request, FCustomNavReleasedData& Released);
	/** Replaces the region's unfinished build by a new one for its changed input and returns the id of its request. */
	FRequestId StartBuild(
		FCustomNavRuntimeRegion& Region, const FCustomNavGeometryLeasePtr& Geometry, FCustomNavReleasedData& Released);
	/**
	 * Supersedes the region's unfinished build, retires its mesh and queues a build of Revision. Returns the id of the new
	 * build's request. Admission checked the request limit, unless the request only frees resources.
	 */
	FRequestId ReplaceBuild(FCustomNavRuntimeRegion& Region, FRevision Revision, FCustomNavReleasedData& Released);
	/** The region's mesh stops being current. Readers may keep it; it counts as retained while they do. */
	void RetireMesh(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released);
	/** Accepts an update that changes no tile: it is finished at once and the mesh stays current. */
	FRequestId CompleteUnchanged(const FCustomNavRuntimeRegion& Region);
	/**
	 * Ends the requests of the region's unfinished build, if there is one: the region submission of a full region, every
	 * waiting tile request of a streaming one.
	 */
	void ResolveBuild(FCustomNavRuntimeRegion& Region, ECustomNavBuildStatus Status,
		const FCustomNavDiagnostics& Diagnostics, FCustomNavReleasedData& Released);
	static void CancelPreparation(const FCustomNavRuntimeRegion& Region);
	static void CancelBake(const FCustomNavRuntimeRegion& Region);
	void CancelBuild(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released);
	/** Removes a region. Its unfinished build ends with Status. */
	void DetachRegion(const FCustomNavRegionKey& Key, ECustomNavBuildStatus Status, FCustomNavReleasedData& Released);
	void TakeRecord(const FCustomNavRequestHandle& Handle, TArray<FCustomNavBuildCompletion>& OutCompletions);
	void TakeRecord(const FCustomNavRequestHandle& Handle, TArray<FCustomNavTileCompletion>& OutCompletions);

	// Streaming regions; the lock must be held here too.
	/** Sets up a streaming region with every tile unloaded. The builder learns of it with the first tile change. */
	FRequestId StartStreaming(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released);
	/** The region matching the key's frame and grid revision, of any mode, or nullptr. */
	[[nodiscard]] FCustomNavRuntimeRegion* FindTileRegion(const FCustomNavTileKey& Key);
	[[nodiscard]] ECustomNavSubmitStatus DecideTile(const FCustomNavTileAdmission& Request,
		FCustomNavTileDecision& OutDecision, FCustomNavDiagnostics& Diagnostics);
	/** Applies a decision of DecideTile and fills the result of the accepted request. */
	void AcceptTile(const FCustomNavTileAdmission& Request, FCustomNavTileDecision& InOutDecision,
		FCustomNavSubmitResult& OutResult, FCustomNavReleasedData& Released);
	[[nodiscard]] FRequestId AddTileRecord(const FCustomNavRuntimeRegion& Region,
		const FCustomNavTileAdmission& Request, const FCustomNavTileDecision& Decision);
	/** Gives the tile its new target, supersedes what waited for the old one and starts a build for it. */
	void ChangeTile(FCustomNavRuntimeRegion& Region, const FCustomNavTileAdmission& Request,
		FCustomNavTileDecision& InOutDecision, FCustomNavReleasedData& Released);
	/** Hands the tile's target to the builder and cuts a running bake of the tile short. Restart the build afterwards. */
	void StageTile(FCustomNavRuntimeRegion& Region, const FIntPoint& Coord, FCustomNavReleasedData& Released);
	/** Hands the tile's target to the builder and starts a build of the region for the new revision. */
	void QueueTile(FCustomNavRuntimeRegion& Region, const FIntPoint& Coord, FCustomNavReleasedData& Released);
	/** Replaces the region's unfinished build without ending its requests. */
	void RestartTileBuild(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released);
	/** Undeclared coordinates the loaded tile needs; none for a tile that does not read the registry. */
	[[nodiscard]] static TArray<FIntPoint> FindMissingInput(
		const FCustomNavRuntimeRegion& Region, const FIntPoint& Coord);
	/** Ends a tile request, as MissingInput when its tile was left out of the publication for that. */
	void FinishTile(const FCustomNavRuntimeRegion& Region, FRequestId Id, ECustomNavBuildStatus Status,
		const FCustomNavDiagnostics& Diagnostics, FRevision Revision);
	/** Ends every waiting tile and geometry request; on publication they carry the region revision. */
	void ResolveTileWaiters(FCustomNavRuntimeRegion& Region, ECustomNavBuildStatus Status,
		const FCustomNavDiagnostics& Diagnostics, FCustomNavReleasedData& Released);
	/** Ends an unfinished tile request; once nothing waits for its tile, the tile returns to its settled state. */
	void CancelTile(const FCustomNavBuildRecord& Record, FRequestId Id, FCustomNavReleasedData& Released);
	[[nodiscard]] ECustomNavSubmitStatus DecideGeometry(const FCustomNavTileGeometryRequest& Request,
		FCustomNavGeometryDecision& OutDecision, FCustomNavDiagnostics& Diagnostics);
	/** Applies a decision of DecideGeometry and fills the result of the accepted request. */
	void AcceptGeometry(const FCustomNavTileGeometryRequest& Request, FCustomNavGeometryDecision& InOutDecision,
		FCustomNavSubmitResult& OutResult, FCustomNavReleasedData& Released);
	/**
	 * Replaces what the coordinate contributes and starts a build when a loaded tile reads the old or the new geometry.
	 * Returns false when none does. Tiles that wait for other input too stay out of the navmesh, so they start no build.
	 */
	[[nodiscard]] bool ChangeGeometry(FCustomNavRuntimeRegion& Region, const FIntPoint& Coord,
		const FCustomNavTileContribution& Contribution, FCustomNavReleasedData& Released);
	/** The loaded tile lacks input of a coordinate other than Coord, so no change of Coord can make it bakeable. */
	[[nodiscard]] static bool IsMissingOtherInput(
		const FCustomNavRuntimeRegion& Region, const FIntPoint& TileCoord, const FIntPoint& Coord);
	[[nodiscard]] FRequestId AddGeometryRecord(
		const FCustomNavRuntimeRegion& Region, const FCustomNavTileKey& Key, FRevision InputRevision);
	/** Ends an unfinished geometry request. What it declared stays: other tiles may be built from it already. */
	void CancelGeometry(const FCustomNavBuildRecord& Record, FRequestId Id);
	/** Drops every tile and all declared geometry of a region whose tile requests were all resolved. */
	static void ReleaseTiles(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released);
	/**
	 * Gives the region a builder state of its own. A streaming region's builder holds the input of its loaded tiles, and
	 * no turn runs to drop it until a tile changes.
	 */
	static void RenewBuild(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released);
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
	FCustomNavRetainedMeshes RetainedMeshes;
	const int32 MaxRegions;
	const int32 MaxResidentTiles;
	/** Resident tiles of every caller-driven region. */
	int32 NumResidentTiles = 0;
#if WITH_DEV_AUTOMATION_TESTS
	const TSharedPtr<ICustomNavRuntimeProbe, ESPMode::ThreadSafe> ProbeForTesting;
#endif
	FInstanceId LastInstanceId = 0;
	/** One counter for all regions, so a region that is removed and submitted again never repeats a revision. */
	FRevision LastRevision = 0;
	/** One counter for all tiles, so a tile that is unloaded and loaded again, anywhere, never repeats a generation. */
	FGeneration LastTileGeneration = 0;
	/** One counter for all accepted tile changes, see FCustomNavTileTarget::DesiredRevision. */
	FRevision LastTileRevision = 0;
	/** One counter for all declared geometry, so a region submitted again never repeats an input revision. */
	FRevision LastInputRevision = 0;
	/** Lets callers refuse submissions before validating input or acquiring the runtime lock. */
	std::atomic<bool> bIsClosed{false};
};
