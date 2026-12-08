// Created by Stalker7274

#include "Navigation/CustomNavigationPathQuery.h"
#include "Navigation/CustomNavigationPathEndpoint.h"
#include "Navigation/CustomNavigationPathQueryState.h"
#include "Navigation/CustomNavigationPathRequest.h"
#include "Navigation/CustomNavigationPathResult.h"
#include "Navigation/Internal/CustomNavigationDetourMesh.h"
#include "Navigation/Internal/CustomNavigationSnapshot.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
#include "Detour/DetourNavMeshQuery.h"
#include "Detour/DetourNode.h"
THIRD_PARTY_INCLUDES_END

using namespace CustomNavRecast;

// Detour reads and writes positions as three packed floats.
static_assert(sizeof(FVector3f) == 3 * sizeof(float), "FVector3f must be three packed floats");

FCustomNavPathQuery::FCustomNavPathQuery()
	: Query(dtAllocNavMeshQuery())
{
}

FCustomNavPathQuery::~FCustomNavPathQuery() = default;

FCustomNavPathResult FCustomNavPathQuery::FindPath(
	const FCustomNavDetourMesh& Mesh, const FCustomNavPathRequest& Request)
{
	check(Request.IsValid());
	FCustomNavPathResult Result;
	if (!PrepareQuery(Mesh, Request.Limits.MaxSearchNodes))
	{
		Result.Status = ECustomNavPathStatus::QueryFailed;
		return Result;
	}
	FCustomNavPathQueryState State;
	FillState(Mesh, Request, State);
	Result.Status = RunSteps(State, Result.Waypoints);
	return Result;
}

bool FCustomNavPathQuery::PrepareQuery(const FCustomNavDetourMesh& Mesh, const int32 MaxSearchNodes)
{
	// init never shrinks the node pool of an earlier query, which would let this search visit more nodes than allowed.
	if (!Query.IsValid() || HasLargerNodePool(MaxSearchNodes))
	{
		Query.Reset(dtAllocNavMeshQuery());
	}
	if (!Query.IsValid())
	{
		return false;
	}
	const dtStatus Status = Query->init(&Mesh.GetNavMesh(), MaxSearchNodes);
	return dtStatusSucceed(Status);
}

bool FCustomNavPathQuery::HasLargerNodePool(const int32 MaxSearchNodes) const
{
	if (!Query.IsValid())
	{
		return false;
	}
	const dtNodePool* NodePool = Query->getNodePool();
	return NodePool != nullptr && NodePool->getMaxNodes() > MaxSearchNodes;
}

void FCustomNavPathQuery::FillState(
	const FCustomNavDetourMesh& Mesh, const FCustomNavPathRequest& Request, FCustomNavPathQueryState& OutState) const
{
	OutState.Query = Query.Get();
	OutState.Filter.setIncludeFlags(FCustomNavDetourMesh::WalkablePolyFlag);
	OutState.Origin = Mesh.GetOrigin();
	OutState.Limits = Request.Limits;
	// An extent is a size, not a position: it only swaps to the Y-up axis order, without the origin offset.
	const FVector& Extent = Request.ProjectionExtent;
	OutState.Extent =
		FVector3f(static_cast<float>(Extent.X), static_cast<float>(Extent.Z), static_cast<float>(Extent.Y));
	OutState.Start.Requested = CustomNavigation::WorldToRecast(Request.Start, OutState.Origin);
	OutState.Goal.Requested = CustomNavigation::WorldToRecast(Request.Goal, OutState.Origin);
}

ECustomNavPathStatus FCustomNavPathQuery::RunSteps(FCustomNavPathQueryState& State, TArray<FVector>& OutWaypoints)
{
	const ECustomNavPathStatus ProjectStatus = ProjectEndpoints(State);
	if (ProjectStatus != ECustomNavPathStatus::None)
	{
		return ProjectStatus;
	}
	const ECustomNavPathStatus CorridorStatus = FindCorridor(State);
	if (CorridorStatus != ECustomNavPathStatus::None)
	{
		return CorridorStatus;
	}
	return FindWaypoints(State, OutWaypoints);
}

ECustomNavPathStatus FCustomNavPathQuery::ProjectEndpoints(FCustomNavPathQueryState& State)
{
	if (!ProjectEndpoint(State, State.Start))
	{
		return ECustomNavPathStatus::QueryFailed;
	}
	if (State.Start.Ref == 0)
	{
		return ECustomNavPathStatus::StartOffMesh;
	}
	if (!ProjectEndpoint(State, State.Goal))
	{
		return ECustomNavPathStatus::QueryFailed;
	}
	if (State.Goal.Ref == 0)
	{
		return ECustomNavPathStatus::GoalOffMesh;
	}
	return ECustomNavPathStatus::None;
}

bool FCustomNavPathQuery::ProjectEndpoint(const FCustomNavPathQueryState& State, FCustomNavPathEndpoint& Endpoint)
{
	const dtStatus Status = State.Query->findNearestPoly(
		&Endpoint.Requested.X, &State.Extent.X, &State.Filter, &Endpoint.Ref, &Endpoint.Projected.X);
	return dtStatusSucceed(Status);
}
