// Created by Stalker7274

#include "Runtime/CustomNavigationRuntime.h"
#include "Runtime/CustomNavigationQueryWorker.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "Runtime/CustomNavigationWorkerThread.h"

FCustomNavSubmitResult FCustomNavRuntime::SubmitProjection(const FCustomNavProjectionSubmission& Submission)
{
	bool bNeedsWake = false;
	const FCustomNavSubmitResult Result = State->SubmitProjection(Submission, bNeedsWake);
	WakeQueryWorkers(bNeedsWake);
	return Result;
}

FCustomNavSubmitResult FCustomNavRuntime::SubmitRaycast(const FCustomNavRaycastSubmission& Submission)
{
	bool bNeedsWake = false;
	const FCustomNavSubmitResult Result = State->SubmitRaycast(Submission, bNeedsWake);
	WakeQueryWorkers(bNeedsWake);
	return Result;
}

FCustomNavSubmitResult FCustomNavRuntime::SubmitReachability(const FCustomNavReachabilitySubmission& Submission)
{
	bool bNeedsWake = false;
	const FCustomNavSubmitResult Result = State->SubmitReachability(Submission, bNeedsWake);
	WakeQueryWorkers(bNeedsWake);
	return Result;
}

void FCustomNavRuntime::CollectProjections(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavProjectionCompletion>& OutCompletions)
{
	State->CollectProjections(InOutHandles, OutCompletions);
}

void FCustomNavRuntime::CollectRaycasts(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavRaycastCompletion>& OutCompletions)
{
	State->CollectRaycasts(InOutHandles, OutCompletions);
}

void FCustomNavRuntime::CollectReachability(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavReachabilityCompletion>& OutCompletions)
{
	State->CollectReachability(InOutHandles, OutCompletions);
}

void FCustomNavRuntime::WakeQueryWorkers(const bool bNeedsWake) const
{
	if (!bNeedsWake)
	{
		return;
	}
	for (const TUniquePtr<FCustomNavQueryWorker>& Worker : QueryWorkers)
	{
		Worker->Thread.Wake();
	}
}
