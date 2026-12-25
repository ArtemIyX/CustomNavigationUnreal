// Created by Stalker7274

#include "Tests/CustomNavigationPublicationTestScene.h"
#include "Runtime/CustomNavigationRuntime.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavPublicationTestScene::FCandidatePtr FCustomNavPublicationTestScene::TakeCandidate(
	FAutomationTestBase& Test, const FCustomNavRuntimeTestEnv& Env)
{
	const bool bIsHeld = Env.GetGate().WaitForHeldPublication();
	const FCandidatePtr Candidate = Env.GetGate().TakeHeldCandidate();
	Test.TestTrue(TEXT("The assembled candidate is held"), bIsHeld && Candidate.IsValid());
	return Candidate;
}

void FCustomNavPublicationTestScene::TestRefusedReplay(FAutomationTestBase& Test, FCustomNavRuntime& Runtime,
	const FCustomNavRegionKey& Key, const FCandidatePtr& Candidate, const ECustomNavPublicationVerdict Expected)
{
	if (!Test.TestTrue(TEXT("There is a candidate to replay"), Candidate.IsValid()))
	{
		return;
	}
	const FCustomNavRegionMeshPtr Winner = Runtime.GetCurrentMesh(Key);
	const ECustomNavPublicationVerdict Verdict = Runtime.ReplayCandidateForTesting(Candidate);
	Test.TestEqual(TEXT("The replayed candidate is refused for its reason"), static_cast<int32>(Verdict),
		static_cast<int32>(Expected));
	Test.TestTrue(TEXT("The winning mesh stays"), Runtime.GetCurrentMesh(Key) == Winner);
}

bool FCustomNavPublicationTestScene::WaitForRelease(const FCandidateWeakPtr& Candidate)
{
	const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
	while (Candidate.IsValid())
	{
		if (FPlatformTime::Seconds() > Deadline)
		{
			return false;
		}
		FPlatformProcess::Sleep(PollSeconds);
	}
	return true;
}

#endif
