// Created by Stalker7274

#include "Navigation/CustomNavigationPathQuery.h"
#include "Navigation/CustomNavigationPathQueryState.h"
#include "Navigation/CustomNavigationPathStatus.h"
#include "Navigation/Internal/CustomNavigationSnapshot.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
#include "Detour/DetourNavMeshQuery.h"
THIRD_PARTY_INCLUDES_END

using namespace CustomNavRecast;

ECustomNavPathStatus FCustomNavPathQuery::FindCorridor(FCustomNavPathQueryState& State)
{
	State.Corridor.SetNumUninitialized(State.Limits.MaxCorridorPolygons);
	int32 CorridorSize = 0;
	const dtStatus Status =
		State.Query->findPath(State.Start.Ref, State.Goal.Ref, &State.Start.Projected.X, &State.Goal.Projected.X,
			&State.Filter, State.Corridor.GetData(), &CorridorSize, State.Limits.MaxCorridorPolygons);
	if (dtStatusFailed(Status) || CorridorSize <= 0)
	{
		return ECustomNavPathStatus::QueryFailed;
	}
	State.Corridor.SetNum(CorridorSize);
	State.bIsPartial = dtStatusDetail(Status, DT_PARTIAL_RESULT);
	// A cut corridor, or a search that gave up before reaching the goal, says nothing about whether the goal is
	// reachable. Running out of nodes after reaching the goal only costs optimality, so that route is kept.
	const bool bIsCorridorCut = dtStatusDetail(Status, DT_BUFFER_TOO_SMALL);
	const bool bIsSearchCut = State.bIsPartial && dtStatusDetail(Status, DT_OUT_OF_NODES);
	if (bIsCorridorCut || bIsSearchCut)
	{
		return ECustomNavPathStatus::QueryLimitExceeded;
	}
	return FindRouteEnd(State);
}

ECustomNavPathStatus FCustomNavPathQuery::FindRouteEnd(FCustomNavPathQueryState& State)
{
	if (!State.bIsPartial)
	{
		State.RouteEnd = State.Goal.Projected;
		return ECustomNavPathStatus::None;
	}
	const dtStatus Status =
		State.Query->closestPointOnPoly(State.Corridor.Last(), &State.Goal.Projected.X, &State.RouteEnd.X, nullptr);
	if (dtStatusFailed(Status))
	{
		return ECustomNavPathStatus::QueryFailed;
	}
	return ECustomNavPathStatus::None;
}

ECustomNavPathStatus FCustomNavPathQuery::FindWaypoints(
	const FCustomNavPathQueryState& State, TArray<FVector>& OutWaypoints)
{
	// Detour flags a buffer that ends up exactly full as too small, so one spare slot tells a route that fits from
	// one that was cut.
	const int32 Capacity = State.Limits.MaxWaypoints + 1;
	TArray<FVector3f> Points;
	Points.SetNumUninitialized(Capacity);
	int32 PointCount = 0;
	const dtStatus Status = State.Query->findStraightPath(&State.Start.Projected.X, &State.RouteEnd.X,
		State.Corridor.GetData(), State.Corridor.Num(), &Points[0].X, nullptr, nullptr, &PointCount, Capacity);
	// A partial straight path means a corridor polygon had no portal to the next one, which a fresh corridor never has.
	if (dtStatusFailed(Status) || dtStatusDetail(Status, DT_PARTIAL_RESULT) || PointCount <= 0)
	{
		return ECustomNavPathStatus::QueryFailed;
	}
	if (dtStatusDetail(Status, DT_BUFFER_TOO_SMALL) || PointCount > State.Limits.MaxWaypoints)
	{
		return ECustomNavPathStatus::QueryLimitExceeded;
	}
	OutWaypoints.Reserve(PointCount);
	for (int32 PointIndex = 0; PointIndex < PointCount; ++PointIndex)
	{
		OutWaypoints.Add(CustomNavigation::RecastToWorld(Points[PointIndex], State.Origin));
	}
	return State.bIsPartial ? ECustomNavPathStatus::Partial : ECustomNavPathStatus::Complete;
}
