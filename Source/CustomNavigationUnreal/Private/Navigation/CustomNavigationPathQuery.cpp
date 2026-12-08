// Created by Stalker7274

#include "Navigation/CustomNavigationPathQuery.h"
#include "Navigation/CustomNavigationPathEndpoint.h"
#include "Navigation/CustomNavigationPathQueryState.h"
#include "Navigation/CustomNavigationPathRequest.h"
#include "Navigation/CustomNavigationPathResult.h"
#include "Navigation/Internal/CustomNavigationDetourMesh.h"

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
	FCustomNavPathQueryState State;
	if (!FillState(Mesh, Request, State))
	{
		Result.Status = ECustomNavPathStatus::InvalidInput;
		return Result;
	}
	if (!ensure(State.Tile != nullptr && State.Tile->header != nullptr)
		|| !PrepareQuery(Mesh, Request.Limits.MaxSearchNodes))
	{
		Result.Status = ECustomNavPathStatus::QueryFailed;
		return Result;
	}
	State.Query = Query.Get();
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

bool FCustomNavPathQuery::FillState(
	const FCustomNavDetourMesh& Mesh, const FCustomNavPathRequest& Request, FCustomNavPathQueryState& OutState)
{
	const dtNavMesh& NavMesh = Mesh.GetNavMesh();
	if (ensure(NavMesh.getMaxTiles() == 1))
	{
		OutState.Tile = NavMesh.getTile(0);
	}
	OutState.Filter.setIncludeFlags(FCustomNavDetourMesh::WalkablePolyFlag);
	OutState.Origin = Mesh.GetOrigin();
	OutState.Limits = Request.Limits;
	const FVector& Extent = Request.ProjectionExtent;
	OutState.Extent = FVector(Extent.X, Extent.Z, Extent.Y);
	return ConvertEndpoint(Request.Start, OutState.Origin, OutState.Start.Requested)
		&& ConvertEndpoint(Request.Goal, OutState.Origin, OutState.Goal.Requested);
}

bool FCustomNavPathQuery::ConvertEndpoint(const FVector& World, const FVector& Origin, FVector& OutLocal)
{
	const double X = World.X - Origin.X;
	const double Y = World.Y - Origin.Y;
	const double Z = World.Z - Origin.Z;
	constexpr double MaxCoordinate = TNumericLimits<float>::Max();
	if (!(FMath::Abs(X) <= MaxCoordinate && FMath::Abs(Y) <= MaxCoordinate && FMath::Abs(Z) <= MaxCoordinate))
	{
		return false;
	}
	OutLocal = FVector(X, Z, Y);
	return true;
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
	const double Center[] = {Endpoint.Requested.X, Endpoint.Requested.Y, Endpoint.Requested.Z};
	const double Extent[] = {State.Extent.X, State.Extent.Y, State.Extent.Z};
	double PrecisePoint[3] = {};
	const dtStatus Status = State.Query->findNearestPolyInTilePrecise(
		State.Tile, Center, Extent, &State.Filter, &Endpoint.Ref, PrecisePoint, &Endpoint.Projected.X);
	if (dtStatusFailed(Status))
	{
		return false;
	}
	if (Endpoint.Ref)
	{
		Endpoint.PreciseProjected = FVector(PrecisePoint[0], PrecisePoint[1], PrecisePoint[2]);
	}
	return true;
}
