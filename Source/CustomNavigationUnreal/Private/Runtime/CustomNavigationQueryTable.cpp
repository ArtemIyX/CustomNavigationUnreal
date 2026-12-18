// Created by Stalker7274

#include "Runtime/CustomNavigationQueryTable.h"
#include "Runtime/CustomNavigationQueryResults.h"

FCustomNavQueryTable::FCustomNavQueryTable(const FCustomNavRuntimeConfig& Config)
	: ResultBytes(Config.MaxPathResultBytes)
	, MaxRequests(Config.MaxPathRequests)
{
}

bool FCustomNavQueryTable::CanEverFit(const FByteCount Bytes) const
{
	return ResultBytes.CanEverFit(Bytes);
}

bool FCustomNavQueryTable::TryAdd(const FRequestId Id, FCustomNavQueryRecord& Record)
{
	if (Records.Num() >= MaxRequests)
	{
		return false;
	}
	if (!ResultBytes.TryReserve(Record.ReservedBytes))
	{
		return false;
	}
	Records.Add(Id, MoveTemp(Record));
	if (Queue.Num() >= QueueLimitFactor * MaxRequests)
	{
		DropStaleIds();
	}
	Queue.PushLast(Id);
	++NumWaiting;
	return true;
}

FCustomNavQueryRecord* FCustomNavQueryTable::TakeNext(const int32 WorkerIndex, FRequestId& OutId)
{
	FCustomNavRunningQuery& RunningQuery = Running[WorkerIndex];
	check(RunningQuery.Id == 0 && RunningQuery.ReservedBytes == 0);
	while (!Queue.IsEmpty())
	{
		OutId = Queue.First();
		Queue.PopFirst();
		FCustomNavQueryRecord* const Record = Records.Find(OutId);
		if (Record != nullptr && !Record->bIsFinished)
		{
			--NumWaiting;
			RunningQuery.Id = OutId;
			RunningQuery.ReservedBytes = Record->ReservedBytes;
			RunningQuery.bIsCancelled.store(false, std::memory_order_relaxed);
			Record->ReservedBytes = 0;
			Record->WorkerIndex = WorkerIndex;
			return Record;
		}
	}
	check(NumWaiting == 0);
	return nullptr;
}

bool FCustomNavQueryTable::IsRunningCancelled(const int32 WorkerIndex) const
{
	return Running[WorkerIndex].bIsCancelled.load(std::memory_order_relaxed);
}

FCustomNavQueryTable::FByteCount FCustomNavQueryTable::Finish(
	const int32 WorkerIndex, const FRequestId Id, FCustomNavQueryResult&& Result)
{
	FCustomNavRunningQuery& RunningQuery = Running[WorkerIndex];
	check(RunningQuery.Id == Id);
	const FByteCount Bytes = RunningQuery.ReservedBytes;
	RunningQuery.Id = 0;
	RunningQuery.ReservedBytes = 0;
	FCustomNavQueryRecord* const Record = Records.Find(Id);
	if (Record == nullptr || Record->bIsFinished)
	{
		return Bytes;
	}
	check(FCustomNavQueryResults::GetKind(Result) == Record->Kind);
	Record->WorkerIndex = INDEX_NONE;
	Record->ReservedBytes = Bytes;
	Complete(*Record, MoveTemp(Result));
	return 0;
}

void FCustomNavQueryTable::ReleaseDrainedBytes(const FByteCount Bytes)
{
	ResultBytes.Release(Bytes);
}

bool FCustomNavQueryTable::Cancel(const FRequestId Id)
{
	FCustomNavQueryRecord* const Record = Records.Find(Id);
	if (Record == nullptr || Record->bIsFinished)
	{
		return false;
	}
	CancelRecord(*Record);
	return true;
}

void FCustomNavQueryTable::CancelRecord(FCustomNavQueryRecord& Record)
{
	if (Record.WorkerIndex != INDEX_NONE)
	{
		Running[Record.WorkerIndex].bIsCancelled.store(true, std::memory_order_relaxed);
	}
	else
	{
		--NumWaiting;
	}
	Complete(Record, FCustomNavQueryResults::MakeCancelled(Record.Kind));
}

void FCustomNavQueryTable::CancelAll()
{
	Queue.Reset();
	for (TPair<FRequestId, FCustomNavQueryRecord>& Pair : Records)
	{
		if (!Pair.Value.bIsFinished)
		{
			CancelRecord(Pair.Value);
		}
	}
}

FCustomNavQueryResult FCustomNavQueryTable::Take(const FRequestId Id, FByteCount& OutReservedBytes)
{
	FCustomNavQueryRecord Record;
	const bool bIsRemoved = Records.RemoveAndCopyValue(Id, Record);
	check(bIsRemoved && Record.bIsFinished);
	OutReservedBytes = Record.ReservedBytes;
	return MoveTemp(Record.Result);
}

bool FCustomNavQueryTable::IsUnfinished(const FRequestId Id) const
{
	const FCustomNavQueryRecord* const Record = Records.Find(Id);
	return Record != nullptr && !Record->bIsFinished;
}

void FCustomNavQueryTable::DropStaleIds()
{
	const int32 NumQueued = Queue.Num();
	for (int32 Index = 0; Index < NumQueued; ++Index)
	{
		const FRequestId Id = Queue.First();
		Queue.PopFirst();
		if (IsUnfinished(Id))
		{
			Queue.PushLast(Id);
		}
	}
}

void FCustomNavQueryTable::Complete(FCustomNavQueryRecord& Record, FCustomNavQueryResult&& Result)
{
	Record.bIsFinished = true;
	Record.Result = MoveTemp(Result);
	FByteCount UsedBytes = FCustomNavQueryResults::GetAllocatedBytes(Record.Result);
	if (UsedBytes > Record.ReservedBytes)
	{
		if (ResultBytes.TryReserve(UsedBytes - Record.ReservedBytes))
		{
			Record.ReservedBytes = UsedBytes;
			return;
		}
		FCustomNavQueryResults::MarkOverBudget(Record.Result);
		UsedBytes = 0;
	}
	ResultBytes.Release(Record.ReservedBytes - UsedBytes);
	Record.ReservedBytes = UsedBytes;
}
