// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationBuildToken.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"
#include "Data/Struct/CustomNavigationRegionBuildRequest.h"
#include "Data/Struct/CustomNavigationRegionUpdateRequest.h"
#include "Data/Struct/CustomNavigationTileResidencyRequest.h"
#include "HAL/CriticalSection.h"
#include "HAL/Event.h"
#include "Runtime/CustomNavigationRuntimeProbe.h"

#if WITH_DEV_AUTOMATION_TESTS

class FCustomNavRuntime;

/**
 * Holds the workers of a runtime at a chosen bake or at the next query until the test lets them go, and records every
 * bake and query. A cancelled bake is let go by itself, as the probe requires; a held query is not.
 */
class FCustomNavRuntimeTestGate final : public ICustomNavRuntimeProbe
{
public:
	/** From now on the builder stops before it bakes this tile. Replaces the tile chosen before. */
	void HoldBake(const FCustomNavRegionKey& Key, const FIntPoint& Coord);
	void ReleaseBakes();
	/** From now on the builder stops after every bake, when a change can no longer cut the bake short. */
	void HoldBakeResults();
	void ReleaseBakeResults();
	[[nodiscard]] bool WaitForHeldBakeResult();
	void HoldPublication();
	void RejectNextCandidate();
	virtual bool ConsumeStaleCandidate() override;
	/** The candidate of the held publication. The gate keeps no reference to it afterwards. */
	[[nodiscard]] FCandidatePtr TakeHeldCandidate();
	void ReleasePublication();
	void ReleasePublicationOnce();
	[[nodiscard]] bool WaitForHeldPublication();
	/** From now on the query worker stops before every query. */
	void HoldQueries();
	void ReleaseQueries();
	void ReleaseAll();
	void StopRuntimeOnNextQuery(FCustomNavRuntime& Runtime);
	void FailDetourAllocationOnNextQuery(int32 NumAllocationsBeforeFailure);
	void ReplaceRegionOnNextGridCapture(FCustomNavRuntime& Runtime, const FCustomNavRegionBuildRequest& Replacement);
	void UpdateRegionOnNextGridCapture(FCustomNavRuntime& Runtime, const FCustomNavRegionUpdateRequest& Update);
	/** The next tile residency submission lets Interleaved through right after it captured its region. */
	void ChangeResidencyOnNextCapture(FCustomNavRuntime& Runtime, const FCustomNavTileResidencyRequest& Interleaved);
	/** Shuts the runtime down from the submitting thread once a submission prepared its geometry, before it is admitted. */
	void ShutdownOnNextGeometryPrepared(FCustomNavRuntime& Runtime);
	/** Replaces the region while a submission's geometry is prepared, before its final admission. */
	void ReplaceRegionOnNextGeometryPrepared(
		FCustomNavRuntime& Runtime, const FCustomNavRegionBuildRequest& Replacement);
	[[nodiscard]] int32 GetNumPreparedGeometry() const;
	void CancelOnNextCollectionBlock(FCustomNavRuntime& Runtime, const FCustomNavRequestHandle& Handle);
	[[nodiscard]] FCustomNavRequestHandle GetReplacementHandle() const { return ReplacementHandle; }

	/** Waits until the builder stopped at the chosen tile. Every stop is reported once. Returns false on a timeout. */
	[[nodiscard]] bool WaitForHeldBake();
	[[nodiscard]] bool WaitForHeldQuery();
	[[nodiscard]] bool WaitForQueryShutdown();

	/** Bakes that were started so far, in order. */
	[[nodiscard]] TArray<FCustomNavBuildToken> GetBakes() const;
	/** Queries that were started so far, in order. */
	[[nodiscard]] TArray<FCustomNavRequestHandle> GetQueries() const;
	/** True when a worker called from the game thread. */
	[[nodiscard]] bool HasUsedGameThread() const;

	virtual void OnBakeStarting(const FCustomNavBuildToken& Token, const FCustomNavCancellation& Cancellation) override;
	virtual void OnQueryStarting(const FCustomNavRequestHandle& Handle) override;
	virtual void OnUpdateGridCaptured() override;
	virtual void OnResidencyCaptured() override;
	virtual void OnGeometryPrepared() override;
	virtual void OnTileBaked() override;
	virtual void OnBuildReadyToPublish(const FCandidatePtr& Candidate) override;
	virtual void OnCollectionBlockFinished() override;

private:
	static constexpr uint32 TimeoutMs = 30000;
	/** How soon a held bake notices its cancellation. */
	static constexpr uint32 CancellationPollMs = 1;

	/** Records the bake and returns true when it is the one to hold. */
	[[nodiscard]] bool RecordBake(const FCustomNavBuildToken& Token);
	/** Records the query and returns true when queries are held. */
	[[nodiscard]] bool RecordQuery(const FCustomNavRequestHandle& Handle, FCustomNavRuntime*& OutRuntimeToStop,
		int32& OutAllocationsBeforeFailure);
	void RecordThread();

	mutable FCriticalSection Lock;
	FCustomNavRegionKey HeldKey;
	FIntPoint HeldCoord = FIntPoint(INDEX_NONE, INDEX_NONE);
	TArray<FCustomNavBuildToken> Bakes;
	TArray<FCustomNavRequestHandle> Queries;
	FCustomNavRuntime* RuntimeToStopOnQuery = nullptr;
	int32 AllocationsBeforeQueryFailure = INDEX_NONE;
	// These hooks are set and called by the test's submitting or collecting thread.
	FCustomNavRuntime* RuntimeToReplaceOnUpdate = nullptr;
	FCustomNavRegionBuildRequest ReplacementRequest;
	TOptional<FCustomNavRegionUpdateRequest> InterleavedUpdate;
	FCustomNavRuntime* RuntimeToChangeOnResidency = nullptr;
	TOptional<FCustomNavTileResidencyRequest> InterleavedResidency;
	int32 NumPreparedGeometry = 0;
	FCustomNavRuntime* RuntimeToStopOnPrepared = nullptr;
	FCustomNavRuntime* RuntimeToReplaceOnPrepared = nullptr;
	FCustomNavRegionBuildRequest PreparedReplacementRequest;
	FCustomNavRequestHandle ReplacementHandle;
	FCustomNavRuntime* RuntimeToCancelOnCollect = nullptr;
	FCustomNavRequestHandle HandleToCancelOnCollect;
	FCandidatePtr HeldCandidate;
	uint8 bHasUsedGameThread : 1 = 0;
	uint8 bIsHoldingQueries : 1 = 0;
	uint8 bIsHoldingPublication : 1 = 0;
	uint8 bRejectNextCandidate : 1 = 0;
	uint8 bHoldNextPublication : 1 = 0;
	uint8 bIsHoldingBakeResults : 1 = 0;

	FEventRef BakeReleased{EEventMode::ManualReset};
	FEventRef QueryReleased{EEventMode::ManualReset};
	FEventRef BakeHeld{EEventMode::AutoReset};
	FEventRef QueryHeld{EEventMode::AutoReset};
	FEventRef QueryShutdownReturned{EEventMode::AutoReset};
	FEventRef BakeResultReleased{EEventMode::ManualReset};
	FEventRef BakeResultHeld{EEventMode::AutoReset};
	FEventRef PublicationReleased{EEventMode::ManualReset};
	FEventRef PublicationHeld{EEventMode::AutoReset};
};

#endif
