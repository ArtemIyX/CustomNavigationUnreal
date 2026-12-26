// Created by Stalker7274

#pragma once

#include "Templates/SharedPointer.h"

/**
 * INTERNAL: for automation tests only. Not a stable API.
 */

struct FCustomNavBuildToken;
struct FCustomNavCancellation;
struct FCustomNavPublicationCandidate;
struct FCustomNavRequestHandle;

/** Lets a test hold the workers of FCustomNavRuntime at a known point instead of relying on timing. */
class ICustomNavRuntimeProbe
{
public:
	using FCandidatePtr = TSharedPtr<const FCustomNavPublicationCandidate, ESPMode::ThreadSafe>;

	virtual ~ICustomNavRuntimeProbe() = default;

	/**
	 * Called on the builder thread right before a tile is baked. The call may block; it must return once Cancellation is
	 * cancelled, because a shutdown waits for it.
	 */
	virtual void OnBakeStarting(const FCustomNavBuildToken& Token, const FCustomNavCancellation& Cancellation) = 0;

	/**
	 * Called after a query took the mesh it runs on and before it searches. Calls can overlap with multiple query workers.
	 * The call may block; shutdown from another thread waits for it to return.
	 */
	virtual void OnQueryStarting(const FCustomNavRequestHandle& Handle) = 0;

#if WITH_DEV_AUTOMATION_TESTS
	/** Runs on the submitting thread, after grid capture and before admission. */
	virtual void OnUpdateGridCaptured() {}
	/** Runs on the submitting thread, after a tile residency submission captured its region and before it plans. */
	virtual void OnResidencyCaptured() {}
	/** Runs after the chunk array is copied and its budget is held, before final admission. */
	virtual void OnGeometryPrepared() {}
	/** Runs on the builder after a tile was baked or failed, before its result is checked. */
	virtual void OnTileBaked() {}
	/**
	 * Runs on the builder after a mesh was assembled, before publication takes the lock. Keeping the candidate lets a test
	 * replay it later with FCustomNavRuntime::ReplayCandidateForTesting.
	 */
	virtual void OnBuildReadyToPublish(const FCandidatePtr& Candidate) {}
	virtual bool ConsumeStaleCandidate() { return false; }
	/** Runs after a collection block releases the lock. */
	virtual void OnCollectionBlockFinished() {}
#endif
};
