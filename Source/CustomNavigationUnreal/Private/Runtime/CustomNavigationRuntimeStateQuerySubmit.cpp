// Created by Stalker7274

#include "Data/Struct/CustomNavigationPathSubmission.h"
#include "Data/Struct/CustomNavigationProjectionSubmission.h"
#include "Data/Struct/CustomNavigationRaycastSubmission.h"
#include "Data/Struct/CustomNavigationReachabilitySubmission.h"
#include "Runtime/CustomNavigationQueryResults.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "Misc/ScopeLock.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

template <typename TRequest>
FCustomNavSubmitResult FCustomNavRuntimeState::SubmitTypedQuery(
	const TRequest& Request, const uint64 CoordinateFrame, bool& bOutNeedsWake)
{
	bOutNeedsWake = false;
	FCustomNavSubmitResult Result;
	if (IsClosed())
	{
		Result.Status = ECustomNavSubmitStatus::ShutDown;
		return Result;
	}
	if (!Request.IsValid())
	{
		Result.Status = ECustomNavSubmitStatus::InvalidInput;
		return Result;
	}
	FCustomNavQueryRecord Record;
	Record.Request.Emplace<TRequest>(Request);
	Record.Kind = FCustomNavQueryResults::GetKind(Record.Request);
	Record.Key = Request.Key;
	Record.ReservedBytes = FCustomNavQueryResults::EstimateBytes(Record.Request);
	return SubmitQuery(Record, CoordinateFrame, bOutNeedsWake);
}

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitPath(
	const FCustomNavPathSubmission& Submission, bool& bOutNeedsWake)
{
#if CPUPROFILERTRACE_ENABLED
	TRACE_CPUPROFILER_EVENT_SCOPE(CustomNav_SubmitPath);
#endif
	return SubmitTypedQuery(Submission.Request, Submission.CoordinateFrame, bOutNeedsWake);
}

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitProjection(
	const FCustomNavProjectionSubmission& Submission, bool& bOutNeedsWake)
{
	return SubmitTypedQuery(Submission.Request, Submission.CoordinateFrame, bOutNeedsWake);
}

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitRaycast(
	const FCustomNavRaycastSubmission& Submission, bool& bOutNeedsWake)
{
	return SubmitTypedQuery(Submission.Request, Submission.CoordinateFrame, bOutNeedsWake);
}

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitReachability(
	const FCustomNavReachabilitySubmission& Submission, bool& bOutNeedsWake)
{
	return SubmitTypedQuery(Submission.Request, Submission.CoordinateFrame, bOutNeedsWake);
}

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitQuery(
	FCustomNavQueryRecord& Record, const uint64 CoordinateFrame, bool& bOutNeedsWake)
{
	FCustomNavSubmitResult Result;
	if (!Queries.CanEverFit(Record.ReservedBytes))
	{
		Result.Status = ECustomNavSubmitStatus::InvalidInput;
		return Result;
	}
	const FScopeLock ScopeLock(&Lock);
	if (IsClosed())
	{
		Result.Status = ECustomNavSubmitStatus::ShutDown;
		return Result;
	}
	const FCustomNavRuntimeRegion* const Region = Regions.Find(Record.Key);
	const bool bHasRegion = Region != nullptr && Region->CoordinateFrame == CoordinateFrame;
	Record.RegionInstanceId = bHasRegion ? Region->InstanceId : 0;
	const FRequestId Id = MakeRequestId();
	const bool bWasIdle = !Queries.HasWaiting();
	if (!Queries.TryAdd(Id, Record))
	{
		Result.Status = ECustomNavSubmitStatus::QueueFull;
		return Result;
	}
	Result.Status = ECustomNavSubmitStatus::Accepted;
	Result.Handle.Id = Id;
	bOutNeedsWake = bWasIdle;
	return Result;
}
