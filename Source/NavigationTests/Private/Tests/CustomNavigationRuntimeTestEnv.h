// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Runtime/CustomNavigationRuntime.h"
#include "Tests/CustomNavigationTileTestEnv.h"

#if WITH_DEV_AUTOMATION_TESTS

class FCustomNavRuntimeTestGate;

/**
 * A runtime whose workers the test can hold, and helpers that poll its results. There is no world, and the test thread
 * only sleeps between polls, so nothing here could hide a dependency on a tick.
 */
class FCustomNavRuntimeTestEnv
{
public:
	static constexpr EAutomationTestFlags Flags = FCustomNavTileTestEnv::Flags;

	explicit FCustomNavRuntimeTestEnv(FAutomationTestBase& InTest);
	/** Lets held workers go, because the runtime waits for them. */
	~FCustomNavRuntimeTestEnv();

	FCustomNavRuntimeTestEnv(const FCustomNavRuntimeTestEnv&) = delete;
	FCustomNavRuntimeTestEnv& operator=(const FCustomNavRuntimeTestEnv&) = delete;

	[[nodiscard]] bool Init(const FCustomNavRuntimeConfig& Config = FCustomNavRuntimeConfig());
	/** Runs with one query worker so tests can hold a search and leave later requests queued. */
	[[nodiscard]] bool InitSerial();

	[[nodiscard]] FCustomNavRuntime& GetRuntime() const { return *Runtime; }
	[[nodiscard]] FCustomNavRuntimeTestGate& GetGate() const { return *Gate; }

	/** Submits the region, waits for it and returns its mesh. Reports failures to the test. */
	[[nodiscard]] FCustomNavRegionMeshPtr BuildRegion(const FCustomNavRegionBuildRequest& Request) const;
	/** Submits a query and waits for its result. */
	[[nodiscard]] FCustomNavPathResult FindPath(const FString& What, const FCustomNavPathSubmission& Submission) const;

	/** Submits the same query Num times and expects every submission to be accepted. */
	[[nodiscard]] TArray<FCustomNavRequestHandle> SubmitPaths(
		const FString& What, const FCustomNavPathSubmission& Submission, int32 Num) const;

	/** Expects an accepted submission and returns its handle. */
	FCustomNavRequestHandle TestAccepted(const FString& What, const FCustomNavSubmitResult& Result) const;
	/** Expects a refused submission, which has no handle. */
	void TestRefused(const FString& What, const FCustomNavSubmitResult& Result, ECustomNavSubmitStatus Expected) const;
	/** Expects a build with this status. */
	void TestBuild(const FString& What, const FCustomNavBuildCompletion& Completion, ECustomNavBuildStatus Expected,
		bool bIsExpectedCurrent) const;
	/**
	 * Expects the current mesh of a region to equal one built from scratch from the same input, so it holds no tile of
	 * an older or a discarded revision.
	 */
	void TestMatchesFreshBuild(const FString& What, const FCustomNavRegionBuildRequest& Input) const;
	/** Expects a cancelled query, which has neither a revision nor waypoints. */
	void TestCancelled(const FString& What, const FCustomNavPathResult& Result) const;
	/** Expects that no request is outstanding and no geometry or route is held. */
	void TestNothingHeld(const FString& What) const;

	/** Polls until every handle has its result. Reports a timeout to the test and returns what there is. */
	[[nodiscard]] TArray<FCustomNavBuildCompletion> WaitForBuilds(
		const FString& What, const TArray<FCustomNavRequestHandle>& Handles) const;
	[[nodiscard]] TArray<FCustomNavPathCompletion> WaitForPaths(
		const FString& What, const TArray<FCustomNavRequestHandle>& Handles) const;
	[[nodiscard]] FCustomNavBuildCompletion WaitForBuild(
		const FString& What, const FCustomNavRequestHandle& Handle) const;
	[[nodiscard]] FCustomNavPathResult WaitForPath(const FString& What, const FCustomNavRequestHandle& Handle) const;

	/** Sets up a streaming region and expects it to complete at once without a mesh. */
	[[nodiscard]] bool SetUpStreaming(const FCustomNavRegionBuildRequest& Request) const;
	/** Submits the load and waits for its publication. Returns the generation of the tile, 0 after a failure. */
	[[nodiscard]] uint64 LoadTile(const FCustomNavTileLoadRequest& Request) const;
	/** Submits the unload and waits for its result. */
	[[nodiscard]] FCustomNavTileCompletion UnloadTile(const FCustomNavTileUnloadRequest& Request) const;
	/** Expects a tile result with this status, and a revision exactly when the status is one of a publication. */
	void TestTile(
		const FString& What, const FCustomNavTileCompletion& Completion, ECustomNavBuildStatus Expected) const;
	[[nodiscard]] TArray<FCustomNavTileCompletion> WaitForTiles(
		const FString& What, const TArray<FCustomNavRequestHandle>& Handles) const;
	[[nodiscard]] FCustomNavTileCompletion WaitForTile(
		const FString& What, const FCustomNavRequestHandle& Handle) const;
	/**
	 * Polls until no geometry is held. The builder drops the tiles of a removed region when its turn ends, which can be
	 * after the results were collected.
	 */
	[[nodiscard]] bool WaitForGeometryRelease(const FString& What) const;

private:
	static constexpr double TimeoutSeconds = 60.0;
	static constexpr float PollSeconds = 0.001f;

	/** Sleeps until the next poll. Returns false and reports an error after the deadline. */
	[[nodiscard]] bool WaitForPoll(const FString& What, double Deadline) const;

	FAutomationTestBase& Test;
	TSharedRef<FCustomNavRuntimeTestGate, ESPMode::ThreadSafe> Gate;
	TUniquePtr<FCustomNavRuntime> Runtime;
};

#endif
