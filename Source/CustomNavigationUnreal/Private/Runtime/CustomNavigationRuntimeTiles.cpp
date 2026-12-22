// Created by Stalker7274

#include "Runtime/CustomNavigationRuntime.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "Runtime/CustomNavigationWorkerThread.h"

FCustomNavSubmitResult FCustomNavRuntime::SubmitTileLoad(const FCustomNavTileLoadRequest& Request)
{
	const FCustomNavSubmitResult Result = State->SubmitTileLoad(Request);
	WakeIfAccepted(Result, *BuildThread);
	return Result;
}

FCustomNavSubmitResult FCustomNavRuntime::SubmitTileUpdate(const FCustomNavTileUpdateRequest& Request)
{
	const FCustomNavSubmitResult Result = State->SubmitTileUpdate(Request);
	WakeIfAccepted(Result, *BuildThread);
	return Result;
}

FCustomNavSubmitResult FCustomNavRuntime::SubmitTileUnload(const FCustomNavTileUnloadRequest& Request)
{
	const FCustomNavSubmitResult Result = State->SubmitTileUnload(Request);
	WakeIfAccepted(Result, *BuildThread);
	return Result;
}

FCustomNavTileResolveResult FCustomNavRuntime::ResolveTile(const FCustomNavTileResolveRequest& Request) const
{
	return State->ResolveTile(Request);
}

void FCustomNavRuntime::CollectTiles(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavTileCompletion>& OutCompletions)
{
	State->CollectTiles(InOutHandles, OutCompletions);
}
