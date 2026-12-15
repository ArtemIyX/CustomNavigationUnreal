// Created by Stalker7274

#include "Runtime/CustomNavigationPathTable.h"
#include "Data/Struct/CustomNavigationRuntimeConfig.h"
#include "HAL/UnrealMemory.h"

FCustomNavPathTable::FCustomNavPathTable(const FCustomNavRuntimeConfig& Config)
	: ResultBytes(Config.MaxPathResultBytes)
	, MaxRequests(Config.MaxPathRequests)
{
}

bool FCustomNavPathTable::CanEverFit(const FCustomNavPathRequest& Request) const
{
	return ResultBytes.CanEverFit(FCustomNavRuntimeConfig::EstimatePathResultBytes(Request.Limits.MaxWaypoints));
}

bool FCustomNavPathTable::TryAdd(
	const FRequestId Id, const FCustomNavPathRequest& Request, const uint64 RegionInstanceId)
{
	if (Records.Num() >= MaxRequests)
	{
		return false;
	}
	const FByteCount Bytes = FCustomNavRuntimeConfig::EstimatePathResultBytes(Request.Limits.MaxWaypoints);
	if (!ResultBytes.TryReserve(Bytes))
	{
		return false;
	}
	FCustomNavPathRecord& Record = Records.Add(Id);
	Record.Request = Request;
	Record.RegionInstanceId = RegionInstanceId;
	Record.ReservedBytes = Bytes;
	if (Queue.Num() >= QueueLimitFactor * MaxRequests)
	{
		DropStaleIds();
	}
	Queue.PushLast(Id);
	return true;
}

const FCustomNavPathRecord* FCustomNavPathTable::TakeNext(FRequestId& OutId)
{
	check(RunningId == 0 && RunningReservedBytes == 0);
	while (!Queue.IsEmpty())
	{
		OutId = Queue.First();
		Queue.PopFirst();
		FCustomNavPathRecord* const Record = Records.Find(OutId);
		if (Record != nullptr && !Record->bIsFinished)
		{
			RunningId = OutId;
			RunningReservedBytes = Record->ReservedBytes;
			Record->ReservedBytes = 0;
			bIsRunningCancelled.store(false, std::memory_order_relaxed);
			return Record;
		}
	}
	return nullptr;
}

bool FCustomNavPathTable::IsRunningCancelled() const
{
	return bIsRunningCancelled.load(std::memory_order_relaxed);
}

FCustomNavPathTable::FByteCount FCustomNavPathTable::Finish(const FRequestId Id, FCustomNavPathResult&& Result)
{
	check(RunningId == Id);
	const FByteCount Bytes = RunningReservedBytes;
	RunningId = 0;
	RunningReservedBytes = 0;
	FCustomNavPathRecord* const Record = Records.Find(Id);
	if (Record == nullptr || Record->bIsFinished)
	{
		return Bytes;
	}
	Record->ReservedBytes = Bytes;
	Complete(*Record, MoveTemp(Result));
	return 0;
}

void FCustomNavPathTable::ReleaseDrainedBytes(const FByteCount Bytes)
{
	ResultBytes.Release(Bytes);
}

bool FCustomNavPathTable::Cancel(const FRequestId Id)
{
	FCustomNavPathRecord* const Record = Records.Find(Id);
	if (Record == nullptr || Record->bIsFinished)
	{
		return false;
	}
	CancelRecord(Id, *Record);
	return true;
}

void FCustomNavPathTable::CancelRecord(const FRequestId Id, FCustomNavPathRecord& Record)
{
	if (RunningId == Id)
	{
		bIsRunningCancelled.store(true, std::memory_order_relaxed);
	}
	FCustomNavPathResult Result;
	Result.Status = ECustomNavPathStatus::Cancelled;
	Complete(Record, MoveTemp(Result));
}

void FCustomNavPathTable::CancelAll()
{
	Queue.Reset();
	for (TPair<FRequestId, FCustomNavPathRecord>& Pair : Records)
	{
		if (!Pair.Value.bIsFinished)
		{
			CancelRecord(Pair.Key, Pair.Value);
		}
	}
}

FCustomNavPathResult FCustomNavPathTable::Take(const FRequestId Id, FByteCount& OutReservedBytes)
{
	FCustomNavPathRecord Record;
	const bool bIsRemoved = Records.RemoveAndCopyValue(Id, Record);
	check(bIsRemoved && Record.bIsFinished);
	OutReservedBytes = Record.ReservedBytes;
	return MoveTemp(Record.Result);
}

bool FCustomNavPathTable::IsUnfinished(const FRequestId Id) const
{
	const FCustomNavPathRecord* const Record = Records.Find(Id);
	return Record != nullptr && !Record->bIsFinished;
}

void FCustomNavPathTable::DropStaleIds()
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

void FCustomNavPathTable::Complete(FCustomNavPathRecord& Record, FCustomNavPathResult&& Result)
{
	Record.bIsFinished = true;
	Record.Result = MoveTemp(Result);
	TArray<FVector>& Waypoints = Record.Result.Waypoints;
	FByteCount UsedBytes = 0;
	if (Waypoints.GetData() != nullptr)
	{
		const SIZE_T AllocatorBytes = FMemory::GetAllocSize(Waypoints.GetData());
		UsedBytes = AllocatorBytes != 0 ? static_cast<FByteCount>(AllocatorBytes)
										: FCustomNavRuntimeConfig::EstimatePathResultBytes(Waypoints.Max());
	}
	if (UsedBytes > Record.ReservedBytes)
	{
		if (ResultBytes.TryReserve(UsedBytes - Record.ReservedBytes))
		{
			Record.ReservedBytes = UsedBytes;
			return;
		}
		Waypoints.Empty();
		Record.Result.Status = ECustomNavPathStatus::QueryLimitExceeded;
		UsedBytes = 0;
	}
	ResultBytes.Release(Record.ReservedBytes - UsedBytes);
	Record.ReservedBytes = UsedBytes;
}
