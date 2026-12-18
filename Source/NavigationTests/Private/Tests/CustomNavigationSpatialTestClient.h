// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Runtime/CustomNavigationRuntime.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * Submits projections, raycasts and reachability searches to a runtime and polls for their results. The test thread only
 * sleeps between polls, so nothing here could hide a dependency on a tick.
 */
class FCustomNavSpatialTestClient
{
public:
	FCustomNavSpatialTestClient(FAutomationTestBase& InTest, FCustomNavRuntime& InRuntime);

	/** Submits a query, expects it to be accepted and waits for its result. */
	[[nodiscard]] FCustomNavProjectionResult Project(
		const FString& What, const FCustomNavProjectionRequest& Request) const;
	[[nodiscard]] FCustomNavRaycastResult Raycast(const FString& What, const FCustomNavRaycastRequest& Request) const;
	[[nodiscard]] FCustomNavReachabilityResult FindReachable(
		const FString& What, const FCustomNavReachabilityRequest& Request) const;

	/** Submits a query and expects it to be accepted. */
	[[nodiscard]] FCustomNavRequestHandle SubmitProjection(
		const FString& What, const FCustomNavProjectionRequest& Request) const;
	[[nodiscard]] FCustomNavRequestHandle SubmitRaycast(
		const FString& What, const FCustomNavRaycastRequest& Request) const;
	[[nodiscard]] FCustomNavRequestHandle SubmitReachability(
		const FString& What, const FCustomNavReachabilityRequest& Request) const;

	/** Polls until the query has its result. Reports a timeout to the test and returns an empty result. */
	[[nodiscard]] FCustomNavProjectionResult WaitForProjection(
		const FString& What, const FCustomNavRequestHandle& Handle) const;
	[[nodiscard]] FCustomNavRaycastResult WaitForRaycast(
		const FString& What, const FCustomNavRequestHandle& Handle) const;
	[[nodiscard]] FCustomNavReachabilityResult WaitForReachability(
		const FString& What, const FCustomNavRequestHandle& Handle) const;
	/** Polls until the query is finished, without collecting it. Returns false after a timeout. */
	[[nodiscard]] bool WaitUntilFinished(const FString& What, const FCustomNavRequestHandle& Handle) const;

	/** Expects a result whose mesh went away: MeshUnavailable without a revision or anything found. */
	void TestUnavailable(const FString& What, const FCustomNavProjectionResult& Result) const;
	void TestUnavailable(const FString& What, const FCustomNavRaycastResult& Result) const;
	void TestUnavailable(const FString& What, const FCustomNavReachabilityResult& Result) const;
	/** Expects a cancelled query, which has no revision and found nothing. */
	void TestCancelled(const FString& What, const FCustomNavProjectionResult& Result) const;
	void TestCancelled(const FString& What, const FCustomNavRaycastResult& Result) const;
	void TestCancelled(const FString& What, const FCustomNavReachabilityResult& Result) const;
	/** Expects a projection on Revision inside the request's box, on the surface at SurfaceZ. */
	void TestProjected(const FString& What, const FCustomNavProjectionResult& Result,
		const FCustomNavProjectionRequest& Request, uint64 Revision, double SurfaceZ) const;
	/** Expects polygons in order of cost, the start first at no cost, all on Revision and within MaxCost. */
	void TestReachableOrder(
		const FString& What, const FCustomNavReachabilityResult& Result, uint64 Revision, float MaxCost) const;
	/** Expects a request the worker refused without a mesh lookup: InvalidInput without a revision. */
	void TestRefusedByWorker(const FString& What, ECustomNavQueryStatus Status, uint64 Revision) const;
	/** Expects every collector but CollectProjections to take nothing for a finished projection and drop its handle. */
	void TestProjectionIgnored(const FString& What, const FCustomNavRequestHandle& Handle) const;

private:
	static constexpr double TimeoutSeconds = 60.0;
	static constexpr float PollSeconds = 0.001f;

	template <typename TCompletion>
	using FCollect = void (FCustomNavRuntime::*)(TArray<FCustomNavRequestHandle>&, TArray<TCompletion>&);

	FCustomNavRequestHandle TestAccepted(const FString& What, const FCustomNavSubmitResult& Result) const;
	template <typename TCompletion>
	[[nodiscard]] decltype(TCompletion::Result) WaitFor(
		const FString& What, const FCustomNavRequestHandle& Handle, FCollect<TCompletion> Collect) const;
	template <typename TCompletion>
	void TestDropped(const FString& What, const FCustomNavRequestHandle& Handle, FCollect<TCompletion> Collect) const;
	/** Sleeps until the next poll. Returns false and reports an error after the deadline. */
	[[nodiscard]] bool WaitForPoll(const FString& What, double Deadline) const;
	void TestEmptyStatus(
		const FString& What, ECustomNavQueryStatus Status, uint64 Revision, ECustomNavQueryStatus Expected) const;

	FAutomationTestBase& Test;
	FCustomNavRuntime& Runtime;
};

#endif
