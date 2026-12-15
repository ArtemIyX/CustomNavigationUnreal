// Created by Stalker7274

#include "Runtime/CustomNavigationRuntime.h"
#include "Runtime/CustomNavigationBuildWork.h"
#include "Runtime/CustomNavigationQueryWork.h"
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
	, QueryWork(MakeUnique<FCustomNavQueryWork>(*State, Config.ProbeForTesting))
	, BuildThread(MakeUnique<FCustomNavWorkerThread>(*BuildWork))
	, QueryThread(MakeUnique<FCustomNavWorkerThread>(*QueryWork))
{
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

bool FCustomNavRuntime::RemoveRegion(const FCustomNavRegionKey& Key)
{
	return State->RemoveRegion(Key);
}

FCustomNavSubmitResult FCustomNavRuntime::SubmitPath(const FCustomNavPathSubmission& Submission)
{
	const FCustomNavSubmitResult Result = State->SubmitPath(Submission);
	WakeIfAccepted(Result, *QueryThread);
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
#endif

void FCustomNavRuntime::Shutdown()
{
	State->Close();
	BuildThread->Stop();
	QueryThread->Stop();
	if (FCustomNavWorkerThread::IsNavigationWorkerThread())
	{
		return;
	}

	const FScopeLock ScopeLock(&ShutdownLock);
	BuildThread->Join();
	QueryThread->Join();
}

bool FCustomNavRuntime::StartThreads()
{
	return BuildThread->Start(TEXT("CustomNavBuilder"), TPri_BelowNormal)
		&& QueryThread->Start(TEXT("CustomNavQuery"), TPri_Normal);
}

void FCustomNavRuntime::WakeIfAccepted(const FCustomNavSubmitResult& Result, FCustomNavWorkerThread& Thread)
{
	if (Result.IsAccepted())
	{
		Thread.Wake();
	}
}
