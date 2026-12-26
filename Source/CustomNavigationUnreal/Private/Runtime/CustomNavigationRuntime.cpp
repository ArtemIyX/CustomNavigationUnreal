// Created by Stalker7274

#include "Runtime/CustomNavigationRuntime.h"
#include "Data/Struct/CustomNavigationPublicationCandidate.h"
#include "Runtime/CustomNavigationBuildWork.h"
#include "Runtime/CustomNavigationQueryWorker.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "Runtime/CustomNavigationWorkerThread.h"
#include "HAL/PlatformProcess.h"
#include "Misc/ScopeLock.h"

TUniquePtr<FCustomNavRuntime> FCustomNavRuntime::Create(const FCustomNavRuntimeConfig& Config)
{
	// Without real threads FRunnableThread needs a tick, which this runtime promises not to need.
	if (!Config.IsValid() || !FPlatformProcess::SupportsMultithreading())
	{
		return nullptr;
	}
	TUniquePtr<FCustomNavRuntime> Runtime(new FCustomNavRuntime(Config));
	if (!Runtime->StartThreads())
	{
		return nullptr;
	}
	return Runtime;
}

FCustomNavRuntime::FCustomNavRuntime(const FCustomNavRuntimeConfig& Config)
	: State(MakeUnique<FCustomNavRuntimeState>(Config))
	, BuildWork(MakeUnique<FCustomNavBuildWork>(*State, Config.ProbeForTesting))
	, BuildThread(MakeUnique<FCustomNavWorkerThread>(*BuildWork))
{
	QueryWorkers.Reserve(Config.NumQueryWorkers);
	for (int32 Index = 0; Index < Config.NumQueryWorkers; ++Index)
	{
		QueryWorkers.Add(MakeUnique<FCustomNavQueryWorker>(*State, Config.ProbeForTesting, Index));
	}
}

FCustomNavRuntime::~FCustomNavRuntime()
{
	Shutdown();
}

FCustomNavSubmitResult FCustomNavRuntime::SubmitRegion(const FCustomNavRegionBuildRequest& Request)
{
	const FCustomNavSubmitResult Result = State->SubmitRegion(Request);
	WakeIfAccepted(Result, *BuildThread);
	return Result;
}

FCustomNavSubmitResult FCustomNavRuntime::SubmitUpdate(const FCustomNavRegionUpdateRequest& Request)
{
	const FCustomNavSubmitResult Result = State->SubmitUpdate(Request);
	WakeIfAccepted(Result, *BuildThread);
	return Result;
}

FCustomNavSubmitResult FCustomNavRuntime::SubmitTileResidency(const FCustomNavTileResidencyRequest& Request)
{
	const FCustomNavSubmitResult Result = State->SubmitTileResidency(Request);
	WakeIfAccepted(Result, *BuildThread);
	return Result;
}

bool FCustomNavRuntime::RemoveRegion(const FCustomNavRegionKey& Key)
{
	return State->RemoveRegion(Key);
}

FCustomNavSubmitResult FCustomNavRuntime::SubmitPath(const FCustomNavPathSubmission& Submission)
{
	bool bNeedsWake = false;
	const FCustomNavSubmitResult Result = State->SubmitPath(Submission, bNeedsWake);
	WakeQueryWorkers(bNeedsWake);
	return Result;
}

bool FCustomNavRuntime::Cancel(const FCustomNavRequestHandle& Handle)
{
	return State->Cancel(Handle);
}

void FCustomNavRuntime::CollectBuilds(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavBuildCompletion>& OutCompletions)
{
	State->CollectBuilds(InOutHandles, OutCompletions);
}

void FCustomNavRuntime::CollectPaths(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavPathCompletion>& OutCompletions)
{
	State->CollectPaths(InOutHandles, OutCompletions);
}

FCustomNavRegionMeshPtr FCustomNavRuntime::GetCurrentMesh(const FCustomNavRegionKey& Key) const
{
	return State->GetCurrentMesh(Key);
}

FCustomNavRuntimeStats FCustomNavRuntime::GetStats() const
{
	return State->GetStats();
}

#if WITH_DEV_AUTOMATION_TESTS
bool FCustomNavRuntime::IsPathFinishedForTesting(const FCustomNavRequestHandle& Handle) const
{
	return State->IsPathFinishedForTesting(Handle);
}

ICustomNavRuntimeProbe::FCandidatePtr FCustomNavRuntime::DuplicateCandidateTileForTesting(
	const ICustomNavRuntimeProbe::FCandidatePtr& Candidate)
{
	if (!Candidate.IsValid() || Candidate->Tiles.Num() != 2)
	{
		return nullptr;
	}
	const TSharedRef<FCustomNavPublicationCandidate, ESPMode::ThreadSafe> Copy =
		MakeShared<FCustomNavPublicationCandidate, ESPMode::ThreadSafe>(*Candidate);
	Copy->Tiles[1] = Copy->Tiles[0];
	return Copy;
}

ICustomNavRuntimeProbe::FCandidatePtr FCustomNavRuntime::ReplaceCandidateTileForTesting(
	const ICustomNavRuntimeProbe::FCandidatePtr& Candidate, const ICustomNavRuntimeProbe::FCandidatePtr& OldCandidate)
{
	if (!Candidate.IsValid() || !OldCandidate.IsValid() || Candidate->Tiles.Num() != 1
		|| OldCandidate->Tiles.Num() != 1)
	{
		return nullptr;
	}
	const TSharedRef<FCustomNavPublicationCandidate, ESPMode::ThreadSafe> Copy =
		MakeShared<FCustomNavPublicationCandidate, ESPMode::ThreadSafe>(*Candidate);
	Copy->Tiles[0] = OldCandidate->Tiles[0];
	return Copy;
}

bool FCustomNavRuntime::IsEmptyCandidateForTesting(const ICustomNavRuntimeProbe::FCandidatePtr& Candidate)
{
	return Candidate.IsValid() && Candidate->bIsWholeRegion && !Candidate->Outcome.Mesh.IsValid()
		&& Candidate->Tiles.IsEmpty();
}

ECustomNavPublicationVerdict FCustomNavRuntime::ReplayCandidateForTesting(
	const ICustomNavRuntimeProbe::FCandidatePtr& Candidate)
{
	check(Candidate.IsValid());
	return State->ReplayCandidateForTesting(*Candidate);
}
#endif

void FCustomNavRuntime::Shutdown()
{
	State->Close();
	BuildThread->Stop();
	for (const TUniquePtr<FCustomNavQueryWorker>& Worker : QueryWorkers)
	{
		Worker->Thread.Stop();
	}
	if (FCustomNavWorkerThread::IsNavigationWorkerThread())
	{
		return;
	}

	const FScopeLock ScopeLock(&ShutdownLock);
	BuildThread->Join();
	for (const TUniquePtr<FCustomNavQueryWorker>& Worker : QueryWorkers)
	{
		Worker->Thread.Join();
	}
}

bool FCustomNavRuntime::StartThreads()
{
	if (!BuildThread->Start(TEXT("CustomNavBuilder"), TPri_BelowNormal))
	{
		return false;
	}
	for (int32 Index = 0; Index < QueryWorkers.Num(); ++Index)
	{
		const FString Name = FString::Printf(TEXT("CustomNavQuery%d"), Index + 1);
		if (!QueryWorkers[Index]->Thread.Start(*Name, TPri_Normal))
		{
			return false;
		}
	}
	return true;
}

void FCustomNavRuntime::WakeIfAccepted(const FCustomNavSubmitResult& Result, FCustomNavWorkerThread& Thread)
{
	if (Result.IsAccepted())
	{
		Thread.Wake();
	}
}
