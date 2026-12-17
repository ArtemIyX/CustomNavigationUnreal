// Created by Stalker7274

#include "Data/Struct/CustomNavigationPathCompletion.h"
#include "Data/Struct/CustomNavigationProjectionCompletion.h"
#include "Data/Struct/CustomNavigationQueryJob.h"
#include "Data/Struct/CustomNavigationRaycastCompletion.h"
#include "Data/Struct/CustomNavigationReachabilityCompletion.h"
#include "Runtime/CustomNavigationQueryResults.h"
#include "Runtime/CustomNavigationRuntimeProbe.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "Misc/ScopeLock.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

template <typename TCompletion>
void FCustomNavRuntimeState::CollectQueries(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<TCompletion>& OutCompletions)
{
	int32 NumPending = 0;
	TArray<TCompletion> Block;
	Block.Reserve(FMath::Min(CollectBlockSize, InOutHandles.Num()));
	TSet<FRequestId> CollectedIds;
	for (int32 First = 0; First < InOutHandles.Num();)
	{
		const FByteCount ReservedBytes = CollectQueryBlock(First, InOutHandles, NumPending, Block);
#if WITH_DEV_AUTOMATION_TESTS
		if (ProbeForTesting.IsValid())
		{
			ProbeForTesting->OnCollectionBlockFinished();
		}
#endif
		for (TCompletion& Completion : Block)
		{
			FCustomNavQueryResults::FreeIfUnavailable(Completion.Result);
			if (NumPending > 0)
			{
				CollectedIds.Add(Completion.Handle.Id);
			}
			OutCompletions.Add(MoveTemp(Completion));
		}
		Block.Reset();
		Queries.ReleaseDrainedBytes(ReservedBytes);
		First += FMath::Min(CollectBlockSize, InOutHandles.Num() - First);
	}
	FinalizeCollectedHandles(InOutHandles, NumPending, CollectedIds);
}

template <typename TCompletion>
FCustomNavRuntimeState::FByteCount FCustomNavRuntimeState::CollectQueryBlock(const int32 First,
	TArray<FCustomNavRequestHandle>& InOutHandles, int32& InOutNumPending, TArray<TCompletion>& OutCompletions)
{
	using FResult = decltype(TCompletion::Result);
	const ECustomNavQueryKind Kind = static_cast<ECustomNavQueryKind>(FCustomNavQueryResult::IndexOfType<FResult>());
	const int32 End = First + FMath::Min(CollectBlockSize, InOutHandles.Num() - First);
	FByteCount ReservedBytes = 0;
	const FScopeLock ScopeLock(&Lock);
	for (int32 Index = First; Index < End; ++Index)
	{
		const FCustomNavRequestHandle Handle = InOutHandles[Index];
		const FCustomNavQueryRecord* const Record = Queries.Find(Handle.Id);
		if (Record == nullptr || Record->Kind != Kind)
		{
			continue;
		}
		if (!Record->bIsFinished)
		{
			InOutHandles[InOutNumPending] = Handle;
			++InOutNumPending;
			continue;
		}
		FByteCount ResultBytes = 0;
		FCustomNavQueryResult Result = TakeQuery(Handle, ResultBytes);
		ReservedBytes += ResultBytes;
		TCompletion& Completion = OutCompletions.AddDefaulted_GetRef();
		Completion.Handle = Handle;
		Completion.Result = MoveTemp(Result.Get<FResult>());
	}
	return ReservedBytes;
}

#if WITH_DEV_AUTOMATION_TESTS
bool FCustomNavRuntimeState::IsPathFinishedForTesting(const FCustomNavRequestHandle& Handle) const
{
	const FScopeLock ScopeLock(&Lock);
	const FCustomNavQueryRecord* const Record = Queries.Find(Handle.Id);
	return Record != nullptr && Record->bIsFinished;
}
#endif

bool FCustomNavRuntimeState::BeginQuery(const int32 WorkerIndex, FCustomNavQueryJob& OutJob)
{
#if CPUPROFILERTRACE_ENABLED
	TRACE_CPUPROFILER_EVENT_SCOPE(CustomNav_DequeueQuery);
#endif
	const FScopeLock ScopeLock(&Lock);
	FCustomNavQueryRecord* const Record = Queries.TakeNext(WorkerIndex, OutJob.Id);
	if (Record == nullptr)
	{
		return false;
	}
	// The record keeps only what collection needs: its kind, key and region instance.
	OutJob.Request = MoveTemp(Record->Request);
	const FCustomNavRuntimeRegion* const Region = FindInstance(Record->Key, Record->RegionInstanceId);
	if (Region != nullptr)
	{
		OutJob.Mesh = Region->Outcome.Mesh;
	}
	return true;
}

bool FCustomNavRuntimeState::IsRunningQueryCancelled(const int32 WorkerIndex) const
{
	return Queries.IsRunningCancelled(WorkerIndex);
}

void FCustomNavRuntimeState::FinishQuery(const int32 WorkerIndex, const FRequestId Id, FCustomNavQueryResult&& Result)
{
#if CPUPROFILERTRACE_ENABLED
	TRACE_CPUPROFILER_EVENT_SCOPE(CustomNav_FinishQuery);
#endif
	FByteCount DrainedBytes = 0;
	{
		const FScopeLock ScopeLock(&Lock);
		DrainedBytes = Queries.Finish(WorkerIndex, Id, MoveTemp(Result));
	}
	if (DrainedBytes > 0)
	{
		FCustomNavQueryResults::FreeStorage(Result);
		Queries.ReleaseDrainedBytes(DrainedBytes);
	}
}

void FCustomNavRuntimeState::CollectPaths(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavPathCompletion>& OutCompletions)
{
#if CPUPROFILERTRACE_ENABLED
	TRACE_CPUPROFILER_EVENT_SCOPE(CustomNav_CollectPaths);
#endif
	CollectQueries(InOutHandles, OutCompletions);
}

void FCustomNavRuntimeState::CollectProjections(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavProjectionCompletion>& OutCompletions)
{
#if CPUPROFILERTRACE_ENABLED
	TRACE_CPUPROFILER_EVENT_SCOPE(CustomNav_CollectProjections);
#endif
	CollectQueries(InOutHandles, OutCompletions);
}

void FCustomNavRuntimeState::CollectRaycasts(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavRaycastCompletion>& OutCompletions)
{
#if CPUPROFILERTRACE_ENABLED
	TRACE_CPUPROFILER_EVENT_SCOPE(CustomNav_CollectRaycasts);
#endif
	CollectQueries(InOutHandles, OutCompletions);
}

void FCustomNavRuntimeState::CollectReachability(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavReachabilityCompletion>& OutCompletions)
{
#if CPUPROFILERTRACE_ENABLED
	TRACE_CPUPROFILER_EVENT_SCOPE(CustomNav_CollectReachability);
#endif
	CollectQueries(InOutHandles, OutCompletions);
}

FCustomNavQueryResult FCustomNavRuntimeState::TakeQuery(
	const FCustomNavRequestHandle& Handle, FByteCount& OutReservedBytes)
{
	const FCustomNavQueryRecord* const Record = Queries.Find(Handle.Id);
	const FCustomNavRegionKey Key = Record->Key;
	const FInstanceId InstanceId = Record->RegionInstanceId;
	FCustomNavQueryResult Result = Queries.Take(Handle.Id, OutReservedBytes);
	// Freshness is checked with extraction under this block's lock.
	const FRevision Revision = FCustomNavQueryResults::GetRevision(Result);
	if (Revision != 0 && !IsCurrent(Key, InstanceId, Revision))
	{
		FCustomNavQueryResults::MarkUnavailable(Result);
	}
	return Result;
}
