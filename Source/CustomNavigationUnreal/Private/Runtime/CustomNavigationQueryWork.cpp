// Created by Stalker7274

#include "Runtime/CustomNavigationQueryWork.h"
#include "Data/Struct/CustomNavigationPathJob.h"
#include "Data/Struct/CustomNavigationPathResult.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"
#include "Query/CustomNavigationDetourMesh.h"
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
	FCustomNavPathJob Job;
	if (!State.BeginPath(WorkerIndex, Job))
	{
		return false;
	}
	if (Probe.IsValid())
	{
		Probe->OnQueryStarting(FCustomNavRequestHandle{Job.Id});
	}
	FCustomNavPathResult Result;
	if (!State.IsRunningPathCancelled(WorkerIndex))
	{
		Result = FindPath(Job);
	}
	State.FinishPath(WorkerIndex, Job.Id, MoveTemp(Result));
	return true;
}

FCustomNavPathResult FCustomNavQueryWork::FindPath(const FCustomNavPathJob& Job)
{
	FCustomNavPathResult Result;
	if (!Job.Mesh.IsValid())
	{
		Result.Status = ECustomNavPathStatus::MeshUnavailable;
		return Result;
	}
	check(Job.Mesh->DetourMesh.IsValid());
#if CPUPROFILERTRACE_ENABLED
	TRACE_CPUPROFILER_EVENT_SCOPE(CustomNav_SolvePath);
#endif
	Result = Query.FindPath(*Job.Mesh->DetourMesh, Job.Request);
	if (Result.Status != ECustomNavPathStatus::InvalidInput)
	{
		Result.Revision = Job.Mesh->Revision;
	}
	// Growing an array leaves slack, and a short route must not hold more than its MaxWaypoints reserved.
	Result.Waypoints.Shrink();
	return Result;
}
