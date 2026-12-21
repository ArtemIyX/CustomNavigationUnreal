// Created by Stalker7274

#include "Runtime/CustomNavigationQueryWork.h"
#include "Data/Struct/CustomNavigationQueryJob.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"
#include "Query/CustomNavigationDetourMesh.h"
#include "Query/CustomNavigationTileCoverage.h"
#include "Runtime/CustomNavigationQueryResults.h"
#include "Runtime/CustomNavigationRuntimeProbe.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

FCustomNavQueryWork::FCustomNavQueryWork(
	FCustomNavRuntimeState& InState, const FProbePtr& InProbe, const int32 InWorkerIndex)
	: State(InState)
	, Probe(InProbe)
	, WorkerIndex(InWorkerIndex)
{
}

bool FCustomNavQueryWork::RunNext()
{
	FCustomNavQueryJob Job;
	if (!State.BeginQuery(WorkerIndex, Job))
	{
		return false;
	}
	if (Probe.IsValid())
	{
		Probe->OnQueryStarting(FCustomNavRequestHandle{Job.Id});
	}
	FCustomNavQueryResult Result =
		State.IsRunningQueryCancelled(WorkerIndex)
			? FCustomNavQueryResults::MakeCancelled(FCustomNavQueryResults::GetKind(Job.Request))
			: RunQuery(Job);
	State.FinishQuery(WorkerIndex, Job.Id, MoveTemp(Result));
	return true;
}

FCustomNavQueryResult FCustomNavQueryWork::RunQuery(const FCustomNavQueryJob& Job)
{
	const ECustomNavQueryKind Kind = FCustomNavQueryResults::GetKind(Job.Request);
	if (!Job.Mesh.IsValid())
	{
		return FCustomNavQueryResults::MakeUnavailable(Kind);
	}
	check(Job.Mesh->DetourMesh.IsValid());
	const FCustomNavRegionMesh& Mesh = *Job.Mesh;
	switch (Kind)
	{
		case ECustomNavQueryKind::Path:
			return FindPath(Mesh, Job.Request.Get<FCustomNavPathRequest>());
		case ECustomNavQueryKind::Projection:
			return Project(Mesh, Job.Request.Get<FCustomNavProjectionRequest>());
		case ECustomNavQueryKind::Raycast:
			return Raycast(Mesh, Job.Request.Get<FCustomNavRaycastRequest>());
		case ECustomNavQueryKind::Reachability:
			return FindReachable(Mesh, Job.Request.Get<FCustomNavReachabilityRequest>());
	}
	checkNoEntry();
	return FCustomNavQueryResults::MakeUnavailable(Kind);
}

FCustomNavQueryResult FCustomNavQueryWork::FindPath(
	const FCustomNavRegionMesh& Mesh, const FCustomNavPathRequest& Request)
{
#if CPUPROFILERTRACE_ENABLED
	TRACE_CPUPROFILER_EVENT_SCOPE(CustomNav_SolvePath);
#endif
	FCustomNavPathResult Result = PathQuery.FindPath(*Mesh.DetourMesh, Request);
	if (Result.Status != ECustomNavPathStatus::InvalidInput)
	{
		Result.Revision = Mesh.Revision;
	}
	FCustomNavTileCoverage::ClassifyPath(Mesh, Request, Result);
	// Growing an array leaves slack, and a short route must not hold more than its MaxWaypoints reserved.
	Result.Waypoints.Shrink();
	return FCustomNavQueryResult(TInPlaceType<FCustomNavPathResult>(), MoveTemp(Result));
}

FCustomNavQueryResult FCustomNavQueryWork::Project(
	const FCustomNavRegionMesh& Mesh, const FCustomNavProjectionRequest& Request)
{
#if CPUPROFILERTRACE_ENABLED
	TRACE_CPUPROFILER_EVENT_SCOPE(CustomNav_Project);
#endif
	FCustomNavProjectionResult Result = SpatialQuery.Project(Mesh, Request);
	FCustomNavTileCoverage::ClassifyProjection(Mesh, Request, Result);
	return FCustomNavQueryResult(TInPlaceType<FCustomNavProjectionResult>(), MoveTemp(Result));
}

FCustomNavQueryResult FCustomNavQueryWork::Raycast(
	const FCustomNavRegionMesh& Mesh, const FCustomNavRaycastRequest& Request)
{
#if CPUPROFILERTRACE_ENABLED
	TRACE_CPUPROFILER_EVENT_SCOPE(CustomNav_Raycast);
#endif
	FCustomNavRaycastResult Result = SpatialQuery.Raycast(Mesh, Request);
	FCustomNavTileCoverage::ClassifyRaycast(Mesh, Request, Result);
	return FCustomNavQueryResult(TInPlaceType<FCustomNavRaycastResult>(), MoveTemp(Result));
}

FCustomNavQueryResult FCustomNavQueryWork::FindReachable(
	const FCustomNavRegionMesh& Mesh, const FCustomNavReachabilityRequest& Request)
{
#if CPUPROFILERTRACE_ENABLED
	TRACE_CPUPROFILER_EVENT_SCOPE(CustomNav_FindReachable);
#endif
	FCustomNavReachabilityResult Result = SpatialQuery.FindReachable(Mesh, Request);
	FCustomNavTileCoverage::ClassifyReachability(Mesh, Request, Result);
	return FCustomNavQueryResult(TInPlaceType<FCustomNavReachabilityResult>(), MoveTemp(Result));
}
