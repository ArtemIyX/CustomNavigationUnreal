// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationBuildRecord.h"

/**
 * Accepted region submissions and tile requests whose result was not collected. Guarded by the lock of
 * FCustomNavRuntimeState.
 */
class FCustomNavBuildTable
{
public:
	using FRequestId = uint64;
	using FRevision = uint64;

	explicit FCustomNavBuildTable(int32 InMaxRequests);

	[[nodiscard]] bool IsFull() const { return Records.Num() >= MaxRequests; }
	[[nodiscard]] int32 Num() const { return Records.Num(); }
	[[nodiscard]] const FCustomNavBuildRecord* Find(FRequestId Id) const { return Records.Find(Id); }
	/**
	 * Admission checks IsFull first. Only requests that free resources, such as unloading tiles, are added to a full
	 * table, so the caller can always shrink the runtime; FCustomNavRuntimeState bounds how far they exceed the limit.
	 */
	void Add(FRequestId Id, const FCustomNavBuildRecord& Record);
	/** Sets the terminal result. Every record is finished exactly once. */
	void Finish(FRequestId Id, ECustomNavBuildStatus Status, const FCustomNavDiagnostics& Diagnostics);
	/** Same, and records the revision that was published for the request. */
	void Finish(
		FRequestId Id, ECustomNavBuildStatus Status, const FCustomNavDiagnostics& Diagnostics, FRevision Revision);
	/** Removes a finished record. */
	[[nodiscard]] FCustomNavBuildRecord Take(FRequestId Id);

private:
	TMap<FRequestId, FCustomNavBuildRecord> Records;
	const int32 MaxRequests;
};
