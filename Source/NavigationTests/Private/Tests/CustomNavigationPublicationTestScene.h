// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationPublicationVerdict.h"
#include "Data/Struct/CustomNavigationRegionKey.h"
#include "Misc/AutomationTest.h"
#include "Runtime/CustomNavigationRuntimeProbe.h"

#if WITH_DEV_AUTOMATION_TESTS

class FCustomNavRuntime;
class FCustomNavRuntimeTestEnv;

/** Candidates that a test takes from the builder right before their publication and replays later. */
class FCustomNavPublicationTestScene
{
public:
	using FCandidatePtr = ICustomNavRuntimeProbe::FCandidatePtr;
	using FCandidateWeakPtr = TWeakPtr<const FCustomNavPublicationCandidate, ESPMode::ThreadSafe>;

	/** Waits until the builder holds an assembled candidate and takes it. Null, with an error, after a timeout. */
	[[nodiscard]] static FCandidatePtr TakeCandidate(FAutomationTestBase& Test, const FCustomNavRuntimeTestEnv& Env);
	/** Expects the region to refuse the candidate for this reason and to keep its mesh. */
	static void TestRefusedReplay(FAutomationTestBase& Test, FCustomNavRuntime& Runtime, const FCustomNavRegionKey& Key,
		const FCandidatePtr& Candidate, ECustomNavPublicationVerdict Expected);
	/** Polls until the builder let go of the candidate. Returns false after a timeout. */
	[[nodiscard]] static bool WaitForRelease(const FCandidateWeakPtr& Candidate);

private:
	static constexpr double TimeoutSeconds = 30.0;
	static constexpr float PollSeconds = 0.001f;
};

#endif
