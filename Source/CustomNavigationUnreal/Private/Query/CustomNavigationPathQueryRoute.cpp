// Created by Stalker7274

#include "Query/CustomNavigationPathQuery.h"
#include "Data/Struct/CustomNavigationPathQueryState.h"
#include "Data/Enums/CustomNavigationPathStatus.h"
#include "Build/CustomNavigationSnapshot.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
#include "Detour/DetourNavMeshQuery.h"
THIRD_PARTY_INCLUDES_END

using namespace CustomNavRecast;

ECustomNavPathStatus FCustomNavPathQuery::FindCorridor(FCustomNavPathQueryState& State)
{
	State.Corridor.SetNumUninitialized(State.Limits.MaxCorridorPolygons);
	int32 CorridorSize = 0;
	State.RouteEnd = State.Goal.Projected;
	const dtStatus Status = State.Query->findPathToClosestReachable(State.Start.Ref, State.Goal.Ref,
		&State.Start.Projected.X, &State.Goal.Projected.X, &State.Filter, State.Corridor.GetData(), &CorridorSize,
		State.Limits.MaxCorridorPolygons, &State.RouteEnd.X);
	if (dtStatusFailed(Status) || CorridorSize <= 0)
	{
		return ECustomNavPathStatus::QueryFailed;
	}
	State.Corridor.SetNum(CorridorSize);
	State.bIsPartial = dtStatusDetail(Status, DT_PARTIAL_RESULT);
	const bool bIsCorridorCut = dtStatusDetail(Status, DT_BUFFER_TOO_SMALL);
	const bool bIsSearchCut = dtStatusDetail(Status, DT_OUT_OF_NODES);
	if (bIsCorridorCut || bIsSearchCut)
	{
		return ECustomNavPathStatus::QueryLimitExceeded;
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
	if (!WriteWaypoints(State, TConstArrayView<FVector3f>(Points.GetData(), PointCount), OutWaypoints))
	{
		return ECustomNavPathStatus::QueryLimitExceeded;
	}
	return State.bIsPartial ? ECustomNavPathStatus::Partial : ECustomNavPathStatus::Complete;
}

bool FCustomNavPathQuery::WriteWaypoints(
	const FCustomNavPathQueryState& State, const TConstArrayView<FVector3f> Points, TArray<FVector>& OutWaypoints)
{
	const FVector& ExactStart = State.Start.PreciseProjected;
	const FVector ExactEnd = State.bIsPartial ? FVector(State.RouteEnd) : State.Goal.PreciseProjected;
	const bool bHasPreciseStart = ExactStart != FVector(State.Start.Projected);
	const bool bHasPreciseGoal = !State.bIsPartial && ExactEnd != FVector(State.Goal.Projected);
	const FVector StartWorld = State.Origin + FVector(ExactStart.X, ExactStart.Z, ExactStart.Y);
	const FVector EndWorld = State.Origin + FVector(ExactEnd.X, ExactEnd.Z, ExactEnd.Y);
	if (Points.Num() == 1 && State.Corridor.Num() == 1 && (bHasPreciseStart || bHasPreciseGoal))
	{
		// The funnel may merge distinct endpoints into one float point. On one
		// convex polygon the exact endpoints can be joined directly.
		if (StartWorld != EndWorld && State.Limits.MaxWaypoints < 2)
		{
			return false;
		}
		OutWaypoints.Reserve(StartWorld == EndWorld ? 1 : 2);
		OutWaypoints.Add(StartWorld);
		if (StartWorld != EndWorld)
		{
			OutWaypoints.Add(EndWorld);
		}
		return true;
	}

	// Keep the funnel's anchors when a precise point differs from its float
	// proxy, so each endpoint is joined to a point on the same polygon.
	const bool bAddStart = bHasPreciseStart && ExactStart != FVector(Points[0]);
	const bool bAddEndAnchor =
		(bHasPreciseGoal || (bHasPreciseStart && Points.Num() == 1)) && Points.Last() != State.RouteEnd;
	const FVector3f& LastAnchor = bAddEndAnchor ? State.RouteEnd : Points.Last();
	const bool bAddEnd = bHasPreciseGoal && ExactEnd != FVector(LastAnchor);
	const int32 WaypointCount = Points.Num() + bAddStart + bAddEndAnchor + bAddEnd;
	if (WaypointCount > State.Limits.MaxWaypoints)
	{
		return false;
	}

	OutWaypoints.Reserve(WaypointCount);
	if (bAddStart)
	{
		OutWaypoints.Add(StartWorld);
	}
	for (const FVector3f& Point : Points)
	{
		OutWaypoints.Add(CustomNavigation::RecastToWorld(Point, State.Origin));
	}
	if (bAddEndAnchor)
	{
		OutWaypoints.Add(CustomNavigation::RecastToWorld(LastAnchor, State.Origin));
	}
	if (bAddEnd)
	{
		OutWaypoints.Add(EndWorld);
	}
	return true;
}
