// Created by Stalker7274

#include "Data/Struct/CustomNavigationPathCompletion.h"
#include "Data/Struct/CustomNavigationPathJob.h"
#include "Runtime/CustomNavigationRuntimeProbe.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "Misc/ScopeLock.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#if WITH_DEV_AUTOMATION_TESTS
bool FCustomNavRuntimeState::IsPathFinishedForTesting(const FCustomNavRequestHandle& Handle) const
{
	const FScopeLock ScopeLock(&Lock);
	const FCustomNavPathRecord* const Record = Paths.Find(Handle.Id);
	return Record != nullptr && Record->bIsFinished;
}
#endif

bool FCustomNavRuntimeState::BeginPath(const int32 WorkerIndex, FCustomNavPathJob& OutJob)
{
#if CPUPROFILERTRACE_ENABLED
	TRACE_CPUPROFILER_EVENT_SCOPE(CustomNav_DequeuePath);
#endif
	const FScopeLock ScopeLock(&Lock);
	const FCustomNavPathRecord* const Record = Paths.TakeNext(WorkerIndex, OutJob.Id);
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

bool FCustomNavRuntimeState::IsRunningPathCancelled(const int32 WorkerIndex) const
{
	return Paths.IsRunningCancelled(WorkerIndex);
}

void FCustomNavRuntimeState::FinishPath(const int32 WorkerIndex, const FRequestId Id, FCustomNavPathResult&& Result)
{
#if CPUPROFILERTRACE_ENABLED
	TRACE_CPUPROFILER_EVENT_SCOPE(CustomNav_FinishPath);
#endif
	FByteCount DrainedBytes = 0;
	{
		const FScopeLock ScopeLock(&Lock);
		DrainedBytes = Paths.Finish(WorkerIndex, Id, MoveTemp(Result));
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
#if CPUPROFILERTRACE_ENABLED
	TRACE_CPUPROFILER_EVENT_SCOPE(CustomNav_CollectPaths);
#endif
	int32 NumPending = 0;
	TArray<FCustomNavPathCompletion> Block;
	Block.Reserve(FMath::Min(CollectBlockSize, InOutHandles.Num()));
	TSet<FRequestId> CollectedIds;
	for (int32 First = 0; First < InOutHandles.Num();)
	{
		const FByteCount ReservedBytes = CollectPathBlock(First, InOutHandles, NumPending, Block);
#if WITH_DEV_AUTOMATION_TESTS
		if (ProbeForTesting.IsValid())
		{
			ProbeForTesting->OnCollectionBlockFinished();
		}
#endif
		for (FCustomNavPathCompletion& Completion : Block)
		{
			if (Completion.Result.Status == ECustomNavPathStatus::MeshUnavailable)
			{
				Completion.Result.Waypoints.Empty();
			}
			if (NumPending > 0)
			{
				CollectedIds.Add(Completion.Handle.Id);
			}
			OutCompletions.Add(MoveTemp(Completion));
		}
		Block.Reset();
		Paths.ReleaseDrainedBytes(ReservedBytes);
		First += FMath::Min(CollectBlockSize, InOutHandles.Num() - First);
	}
	FinalizeCollectedHandles(InOutHandles, NumPending, CollectedIds);
}

FCustomNavRuntimeState::FByteCount FCustomNavRuntimeState::CollectPathBlock(const int32 First,
	TArray<FCustomNavRequestHandle>& InOutHandles, int32& InOutNumPending,
	TArray<FCustomNavPathCompletion>& OutCompletions)
{
	const int32 End = First + FMath::Min(CollectBlockSize, InOutHandles.Num() - First);
	FByteCount ReservedBytes = 0;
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
			FByteCount ResultBytes = 0;
			OutCompletions.Add(TakePath(Handle, ResultBytes));
			ReservedBytes += ResultBytes;
			continue;
		}
		InOutHandles[InOutNumPending] = Handle;
		++InOutNumPending;
	}
	return ReservedBytes;
}

FCustomNavPathCompletion FCustomNavRuntimeState::TakePath(
	const FCustomNavRequestHandle& Handle, FByteCount& OutReservedBytes)
{
	const FCustomNavPathRecord* const Record = Paths.Find(Handle.Id);
	const FCustomNavRegionKey Key = Record->Request.Key;
	const FInstanceId InstanceId = Record->RegionInstanceId;
	FCustomNavPathCompletion Completion;
	Completion.Handle = Handle;
	Completion.Result = Paths.Take(Handle.Id, OutReservedBytes);
	// Freshness is checked with extraction under this block's lock.
	const FRevision Revision = Completion.Result.Revision;
	if (Revision != 0 && !IsCurrent(Key, InstanceId, Revision))
	{
		Completion.Result.Revision = 0;
		Completion.Result.Status = ECustomNavPathStatus::MeshUnavailable;
	}
	return Completion;
}
