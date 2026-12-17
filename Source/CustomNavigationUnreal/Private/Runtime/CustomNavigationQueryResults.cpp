// Created by Stalker7274

#include "Runtime/CustomNavigationQueryResults.h"
#include "Data/Struct/CustomNavigationRuntimeConfig.h"
#include "HAL/UnrealMemory.h"

static_assert(
	FCustomNavQueryRequest::IndexOfType<FCustomNavPathRequest>() == static_cast<SIZE_T>(ECustomNavQueryKind::Path),
	"Request order must match ECustomNavQueryKind");
static_assert(FCustomNavQueryRequest::IndexOfType<FCustomNavProjectionRequest>()
				  == static_cast<SIZE_T>(ECustomNavQueryKind::Projection),
	"Request order must match ECustomNavQueryKind");
static_assert(FCustomNavQueryRequest::IndexOfType<FCustomNavRaycastRequest>()
				  == static_cast<SIZE_T>(ECustomNavQueryKind::Raycast),
	"Request order must match ECustomNavQueryKind");
static_assert(FCustomNavQueryRequest::IndexOfType<FCustomNavReachabilityRequest>()
				  == static_cast<SIZE_T>(ECustomNavQueryKind::Reachability),
	"Request order must match ECustomNavQueryKind");
static_assert(
	FCustomNavQueryResult::IndexOfType<FCustomNavPathResult>() == static_cast<SIZE_T>(ECustomNavQueryKind::Path),
	"Result order must match ECustomNavQueryKind");
static_assert(FCustomNavQueryResult::IndexOfType<FCustomNavProjectionResult>()
				  == static_cast<SIZE_T>(ECustomNavQueryKind::Projection),
	"Result order must match ECustomNavQueryKind");
static_assert(
	FCustomNavQueryResult::IndexOfType<FCustomNavRaycastResult>() == static_cast<SIZE_T>(ECustomNavQueryKind::Raycast),
	"Result order must match ECustomNavQueryKind");
static_assert(FCustomNavQueryResult::IndexOfType<FCustomNavReachabilityResult>()
				  == static_cast<SIZE_T>(ECustomNavQueryKind::Reachability),
	"Result order must match ECustomNavQueryKind");

template <typename TResult, typename TStatus>
FCustomNavQueryResult FCustomNavQueryResults::MakeTyped(const TStatus Status)
{
	TResult Result;
	Result.Status = Status;
	return FCustomNavQueryResult(TInPlaceType<TResult>(), MoveTemp(Result));
}

template <typename TElement>
FCustomNavQueryResults::FByteCount FCustomNavQueryResults::GetArrayBytes(const TArray<TElement>& Array)
{
	if (Array.GetData() == nullptr)
	{
		return 0;
	}
	// GetAllocSize only reads the allocator's bookkeeping; it takes a mutable pointer for historical reasons.
	const SIZE_T AllocatorBytes = FMemory::GetAllocSize(const_cast<TElement*>(Array.GetData()));
	if (AllocatorBytes != 0)
	{
		return static_cast<FByteCount>(AllocatorBytes);
	}
	const SIZE_T Bytes = static_cast<SIZE_T>(Array.Max()) * sizeof(TElement);
	return FCustomNavRuntimeConfig::EstimateAllocationBytes(Bytes, alignof(TElement));
}

template <typename TResult>
void FCustomNavQueryResults::ResetToStatus(TResult& Result, const ECustomNavQueryStatus Status)
{
	Result = TResult();
	Result.Status = Status;
}

ECustomNavQueryKind FCustomNavQueryResults::GetKind(const FCustomNavQueryRequest& Request)
{
	return static_cast<ECustomNavQueryKind>(Request.GetIndex());
}

ECustomNavQueryKind FCustomNavQueryResults::GetKind(const FCustomNavQueryResult& Result)
{
	return static_cast<ECustomNavQueryKind>(Result.GetIndex());
}

FCustomNavQueryResults::FByteCount FCustomNavQueryResults::EstimateBytes(const FCustomNavQueryRequest& Request)
{
	switch (GetKind(Request))
	{
		case ECustomNavQueryKind::Path:
			return FCustomNavRuntimeConfig::EstimatePathResultBytes(
				Request.Get<FCustomNavPathRequest>().Limits.MaxWaypoints);
		case ECustomNavQueryKind::Reachability:
			return FCustomNavRuntimeConfig::EstimateReachabilityResultBytes(
				Request.Get<FCustomNavReachabilityRequest>().Limits.MaxPolygons);
		case ECustomNavQueryKind::Projection:
		case ECustomNavQueryKind::Raycast:
			return 0;
	}
	checkNoEntry();
	return 0;
}

FCustomNavQueryResult FCustomNavQueryResults::MakeCancelled(const ECustomNavQueryKind Kind)
{
	return MakeWithStatus(Kind, ECustomNavPathStatus::Cancelled, ECustomNavQueryStatus::Cancelled);
}

FCustomNavQueryResult FCustomNavQueryResults::MakeUnavailable(const ECustomNavQueryKind Kind)
{
	return MakeWithStatus(Kind, ECustomNavPathStatus::MeshUnavailable, ECustomNavQueryStatus::MeshUnavailable);
}

FCustomNavQueryResults::FRevision FCustomNavQueryResults::GetRevision(const FCustomNavQueryResult& Result)
{
	switch (GetKind(Result))
	{
		case ECustomNavQueryKind::Path:
			return Result.Get<FCustomNavPathResult>().Revision;
		case ECustomNavQueryKind::Projection:
			return Result.Get<FCustomNavProjectionResult>().Revision;
		case ECustomNavQueryKind::Raycast:
			return Result.Get<FCustomNavRaycastResult>().Revision;
		case ECustomNavQueryKind::Reachability:
			return Result.Get<FCustomNavReachabilityResult>().Revision;
	}
	checkNoEntry();
	return 0;
}

void FCustomNavQueryResults::MarkUnavailable(FCustomNavQueryResult& Result)
{
	switch (GetKind(Result))
	{
		case ECustomNavQueryKind::Path:
		{
			FCustomNavPathResult& Path = Result.Get<FCustomNavPathResult>();
			Path.Status = ECustomNavPathStatus::MeshUnavailable;
			Path.Revision = 0;
			return;
		}
		case ECustomNavQueryKind::Projection:
			ResetToStatus(Result.Get<FCustomNavProjectionResult>(), ECustomNavQueryStatus::MeshUnavailable);
			return;
		case ECustomNavQueryKind::Raycast:
			ResetToStatus(Result.Get<FCustomNavRaycastResult>(), ECustomNavQueryStatus::MeshUnavailable);
			return;
		case ECustomNavQueryKind::Reachability:
		{
			FCustomNavReachabilityResult& Reachability = Result.Get<FCustomNavReachabilityResult>();
			Reachability.Status = ECustomNavQueryStatus::MeshUnavailable;
			Reachability.Revision = 0;
			Reachability.Truncation = ECustomNavReachabilityTruncation::None;
			Reachability.StartPolygon = FCustomNavPolygonRef();
			return;
		}
	}
	checkNoEntry();
}

FCustomNavQueryResults::FByteCount FCustomNavQueryResults::GetAllocatedBytes(const FCustomNavQueryResult& Result)
{
	switch (GetKind(Result))
	{
		case ECustomNavQueryKind::Path:
			return GetArrayBytes(Result.Get<FCustomNavPathResult>().Waypoints);
		case ECustomNavQueryKind::Reachability:
			return GetArrayBytes(Result.Get<FCustomNavReachabilityResult>().Polygons);
		case ECustomNavQueryKind::Projection:
		case ECustomNavQueryKind::Raycast:
			return 0;
	}
	checkNoEntry();
	return 0;
}

void FCustomNavQueryResults::FreeStorage(FCustomNavQueryResult& Result)
{
	FCustomNavPathResult* const Path = Result.TryGet<FCustomNavPathResult>();
	if (Path != nullptr)
	{
		Path->Waypoints.Empty();
		return;
	}
	FCustomNavReachabilityResult* const Reachability = Result.TryGet<FCustomNavReachabilityResult>();
	if (Reachability != nullptr)
	{
		Reachability->Polygons.Empty();
	}
}

void FCustomNavQueryResults::MarkOverBudget(FCustomNavQueryResult& Result)
{
	FCustomNavPathResult* const Path = Result.TryGet<FCustomNavPathResult>();
	if (Path != nullptr)
	{
		Path->Waypoints.Empty();
		Path->Status = ECustomNavPathStatus::QueryLimitExceeded;
		return;
	}
	FCustomNavReachabilityResult* const Reachability = Result.TryGet<FCustomNavReachabilityResult>();
	if (Reachability != nullptr)
	{
		const FRevision Revision = Reachability->Revision;
		ResetToStatus(*Reachability, ECustomNavQueryStatus::QueryLimitExceeded);
		Reachability->Revision = Revision;
	}
}

void FCustomNavQueryResults::FreeIfUnavailable(FCustomNavPathResult& Result)
{
	if (Result.Status == ECustomNavPathStatus::MeshUnavailable)
	{
		Result.Waypoints.Empty();
	}
}

void FCustomNavQueryResults::FreeIfUnavailable(FCustomNavProjectionResult& /*Result*/) {}

void FCustomNavQueryResults::FreeIfUnavailable(FCustomNavRaycastResult& /*Result*/) {}

void FCustomNavQueryResults::FreeIfUnavailable(FCustomNavReachabilityResult& Result)
{
	if (Result.Status == ECustomNavQueryStatus::MeshUnavailable)
	{
		Result.Polygons.Empty();
	}
}

FCustomNavQueryResult FCustomNavQueryResults::MakeWithStatus(
	const ECustomNavQueryKind Kind, const ECustomNavPathStatus PathStatus, const ECustomNavQueryStatus QueryStatus)
{
	switch (Kind)
	{
		case ECustomNavQueryKind::Path:
			return MakeTyped<FCustomNavPathResult>(PathStatus);
		case ECustomNavQueryKind::Projection:
			return MakeTyped<FCustomNavProjectionResult>(QueryStatus);
		case ECustomNavQueryKind::Raycast:
			return MakeTyped<FCustomNavRaycastResult>(QueryStatus);
		case ECustomNavQueryKind::Reachability:
			return MakeTyped<FCustomNavReachabilityResult>(QueryStatus);
	}
	checkNoEntry();
	return FCustomNavQueryResult();
}
