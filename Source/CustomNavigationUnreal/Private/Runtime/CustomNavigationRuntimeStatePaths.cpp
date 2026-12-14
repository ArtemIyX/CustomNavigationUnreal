// Created by Stalker7274

#include "Data/Struct/CustomNavigationPathCompletion.h"
#include "Data/Struct/CustomNavigationPathJob.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "Misc/ScopeLock.h"

bool FCustomNavRuntimeState::BeginPath(FCustomNavPathJob& OutJob)
{
	const FScopeLock ScopeLock(&Lock);
	const FCustomNavPathRecord* const Record = Paths.TakeNext(OutJob.Id);
	if (Record == nullptr)
	{
		return false;
	}
	OutJob.Request = Record->Request;
	const FCustomNavRuntimeRegion* const Region = FindInstance(Record->Request.Key, Record->RegionInstanceId);
	if (Region != nullptr)
	{
		OutJob.Mesh = Region->Outcome.Mesh;
	}
	return true;
}

void FCustomNavRuntimeState::FinishPath(const FRequestId Id, FCustomNavPathResult&& Result)
{
	const FScopeLock ScopeLock(&Lock);
	Paths.Finish(Id, MoveTemp(Result));
}

void FCustomNavRuntimeState::CollectPaths(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavPathCompletion>& OutCompletions)
{
	int32 NumPending = 0;
	const FScopeLock ScopeLock(&Lock);
	for (int32 Index = 0; Index < InOutHandles.Num(); ++Index)
	{
		const FCustomNavRequestHandle Handle = InOutHandles[Index];
		const FCustomNavPathRecord* const Record = Paths.Find(Handle.Id);
		if (Record == nullptr)
		{
			continue;
		}
		if (Record->bIsFinished)
		{
			OutCompletions.Add(TakePath(Handle));
			continue;
		}
		InOutHandles[NumPending] = Handle;
		++NumPending;
	}
	InOutHandles.SetNum(NumPending, EAllowShrinking::No);
}

FCustomNavPathCompletion FCustomNavRuntimeState::TakePath(const FCustomNavRequestHandle& Handle)
{
	const FCustomNavPathRecord* const Record = Paths.Find(Handle.Id);
	const FCustomNavRegionKey Key = Record->Request.Key;
	const FInstanceId InstanceId = Record->RegionInstanceId;
	FCustomNavPathCompletion Completion;
	Completion.Handle = Handle;
	Completion.Result = Paths.Take(Handle.Id);
	const FRevision Revision = Completion.Result.Revision;
	if (Revision != 0 && !IsCurrent(Key, InstanceId, Revision))
	{
		Completion.Result = FCustomNavPathResult();
		Completion.Result.Status = ECustomNavPathStatus::MeshUnavailable;
	}
	return Completion;
}
