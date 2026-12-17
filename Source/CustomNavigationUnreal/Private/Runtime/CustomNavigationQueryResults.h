// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationQueryKind.h"
#include "Data/Struct/CustomNavigationQueryRequest.h"
#include "Data/Struct/CustomNavigationQueryResult.h"

/**
 * What the shared query queue needs to know about the requests and results of every query kind: reservations, the
 * revision a result was found on, and the results it makes itself (cancelled, unavailable, over budget).
 */
class FCustomNavQueryResults
{
public:
	using FByteCount = int64;
	using FRevision = uint64;

	[[nodiscard]] static ECustomNavQueryKind GetKind(const FCustomNavQueryRequest& Request);
	[[nodiscard]] static ECustomNavQueryKind GetKind(const FCustomNavQueryResult& Result);
	/** Result bytes a query reserves while it waits and runs: enough for its largest result. */
	[[nodiscard]] static FByteCount EstimateBytes(const FCustomNavQueryRequest& Request);
	[[nodiscard]] static FCustomNavQueryResult MakeCancelled(ECustomNavQueryKind Kind);
	[[nodiscard]] static FCustomNavQueryResult MakeUnavailable(ECustomNavQueryKind Kind);
	/** Revision the result was found on; 0 when no mesh was used. */
	[[nodiscard]] static FRevision GetRevision(const FCustomNavQueryResult& Result);
	/**
	 * Turns a result whose mesh is no longer current into MeshUnavailable without a revision. Its storage is kept, so the
	 * collector can free it after releasing the lock (FreeIfUnavailable).
	 */
	static void MarkUnavailable(FCustomNavQueryResult& Result);
	/** Heap bytes the result holds. */
	[[nodiscard]] static FByteCount GetAllocatedBytes(const FCustomNavQueryResult& Result);
	static void FreeStorage(FCustomNavQueryResult& Result);
	/**
	 * Frees the storage of a result that does not fit the memory limit and reports QueryLimitExceeded. The revision stays,
	 * so the freshness check still applies.
	 */
	static void MarkOverBudget(FCustomNavQueryResult& Result);

	static void FreeIfUnavailable(FCustomNavPathResult& Result);
	static void FreeIfUnavailable(FCustomNavProjectionResult& Result);
	static void FreeIfUnavailable(FCustomNavRaycastResult& Result);
	static void FreeIfUnavailable(FCustomNavReachabilityResult& Result);

private:
	[[nodiscard]] static FCustomNavQueryResult MakeWithStatus(
		ECustomNavQueryKind Kind, ECustomNavPathStatus PathStatus, ECustomNavQueryStatus QueryStatus);
	template <typename TResult, typename TStatus> [[nodiscard]] static FCustomNavQueryResult MakeTyped(TStatus Status);
	template <typename TElement> [[nodiscard]] static FByteCount GetArrayBytes(const TArray<TElement>& Array);
	/** Clears a result without storage and leaves only the status. */
	template <typename TResult> static void ResetToStatus(TResult& Result, ECustomNavQueryStatus Status);
};
