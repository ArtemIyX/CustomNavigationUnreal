// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Containers/Deque.h"
#include "Data/Struct/CustomNavigationPathRecord.h"
#include "Runtime/CustomNavigationMemoryBudget.h"

struct FCustomNavRuntimeConfig;

/**
 * Accepted path submissions whose result was not collected, and the order they run in. Guarded by the lock of
 * FCustomNavRuntimeState.
 */
class FCustomNavPathTable
{
public:
	using FRequestId = uint64;
	using FByteCount = FCustomNavMemoryBudget::FByteCount;

	explicit FCustomNavPathTable(const FCustomNavRuntimeConfig& Config);

	/** Largest waypoint memory a query with this limit can return. */
	[[nodiscard]] static FByteCount ComputeMaxResultBytes(int32 MaxWaypoints);
	/** False when the query could not be accepted even with nothing else outstanding. */
	[[nodiscard]] bool CanEverFit(const FCustomNavPathRequest& Request) const;
	/** Queues a query with room for its largest result. Returns false, changing nothing, when a limit is reached. */
	[[nodiscard]] bool TryAdd(FRequestId Id, const FCustomNavPathRequest& Request, uint64 RegionInstanceId);
	/** Takes the oldest query that was not cancelled meanwhile; nullptr when none waits. */
	[[nodiscard]] const FCustomNavPathRecord* TakeNext(FRequestId& OutId);
	/** Stores the result of a query, unless it was cancelled while it ran. */
	void Finish(FRequestId Id, FCustomNavPathResult&& Result);
	/** Ends an unfinished query as Cancelled. Returns false if it is finished or unknown. */
	[[nodiscard]] bool Cancel(FRequestId Id);
	void CancelAll();
	[[nodiscard]] const FCustomNavPathRecord* Find(FRequestId Id) const { return Records.Find(Id); }
	/** Removes a finished query and frees its share of the limits. */
	[[nodiscard]] FCustomNavPathResult Take(FRequestId Id);

	[[nodiscard]] int32 Num() const { return Records.Num(); }
	[[nodiscard]] FByteCount GetReservedBytes() const { return ResultBytes.GetReserved(); }

private:
	/** The queue may hold this many times the request limit before its stale ids are dropped. */
	static constexpr int64 QueueLimitFactor = 2;

	[[nodiscard]] bool IsUnfinished(FRequestId Id) const;
	/** Removes the ids of cancelled queries from the queue and keeps the order of the others. */
	void DropStaleIds();
	void Complete(FCustomNavPathRecord& Record, FCustomNavPathResult&& Result);

	TMap<FRequestId, FCustomNavPathRecord> Records;
	/**
	 * Also holds the ids of cancelled queries until the worker passes them or DropStaleIds removes them. They do not
	 * count against the request limit: a caller that cancelled and collected a query has its place back at once.
	 */
	TDeque<FRequestId> Queue;
	FCustomNavMemoryBudget ResultBytes;
	const int32 MaxRequests;
};
