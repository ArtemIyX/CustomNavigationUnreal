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

FCustomNavSubmitResult FCustomNavRuntime::SubmitTileGeometry(const FCustomNavTileGeometryRequest& Request)
{
	const FCustomNavSubmitResult Result = State->SubmitTileGeometry(Request);
	WakeIfAccepted(Result, *BuildThread);
	return Result;
}

bool FCustomNavRuntime::GetTileState(const FCustomNavTileKey& Key, FCustomNavTileState& OutState) const
{
	return State->GetTileState(Key, OutState);
}

void FCustomNavRuntime::CollectTiles(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavTileCompletion>& OutCompletions)
{
	State->CollectTiles(InOutHandles, OutCompletions);
}
