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

bool FCustomNavRuntimeState::IsRunningPathCancelled() const
{
	return Paths.IsRunningCancelled();
}

void FCustomNavRuntimeState::FinishPath(const FRequestId Id, FCustomNavPathResult&& Result)
{
	FByteCount DrainedBytes = 0;
	{
		const FScopeLock ScopeLock(&Lock);
		DrainedBytes = Paths.Finish(Id, MoveTemp(Result));
	}
	if (DrainedBytes > 0)
	{
		Result.Waypoints.Empty();
		Paths.ReleaseDrainedBytes(DrainedBytes);
	}
}

void FCustomNavRuntimeState::CollectPaths(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavPathCompletion>& OutCompletions)
{
	int32 NumPending = 0;
	for (int32 First = 0; First < InOutHandles.Num(); First += CollectBlockSize)
	{
		CollectPathBlock(First, InOutHandles, NumPending, OutCompletions);
	}
	InOutHandles.SetNum(NumPending, EAllowShrinking::No);
}

void FCustomNavRuntimeState::CollectPathBlock(const int32 First, TArray<FCustomNavRequestHandle>& InOutHandles,
	int32& InOutNumPending, TArray<FCustomNavPathCompletion>& OutCompletions)
{
	const int32 End = First + FMath::Min(CollectBlockSize, InOutHandles.Num() - First);
	const FScopeLock ScopeLock(&Lock);
	for (int32 Index = First; Index < End; ++Index)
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
		InOutHandles[InOutNumPending] = Handle;
		++InOutNumPending;
	}
}

FCustomNavPathCompletion FCustomNavRuntimeState::TakePath(const FCustomNavRequestHandle& Handle)
{
	const FCustomNavPathRecord* const Record = Paths.Find(Handle.Id);
	const FCustomNavRegionKey Key = Record->Request.Key;
	const FInstanceId InstanceId = Record->RegionInstanceId;
	FCustomNavPathCompletion Completion;
	Completion.Handle = Handle;
	Completion.Result = Paths.Take(Handle.Id);
	// Freshness is checked with extraction under this block's lock.
	const FRevision Revision = Completion.Result.Revision;
	if (Revision != 0 && !IsCurrent(Key, InstanceId, Revision))
	{
		Completion.Result = FCustomNavPathResult();
		Completion.Result.Status = ECustomNavPathStatus::MeshUnavailable;
	}
	return Completion;
}
