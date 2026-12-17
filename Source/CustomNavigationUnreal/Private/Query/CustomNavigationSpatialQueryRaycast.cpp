// Created by Stalker7274

#include "Query/CustomNavigationSpatialQuery.h"
#include "Data/Struct/CustomNavigationRaycastRequest.h"
#include "Data/Struct/CustomNavigationRaycastResult.h"
#include "Data/Struct/CustomNavigationReachabilityLimits.h"
#include "Data/Struct/CustomNavigationRegionMesh.h"
#include "Data/Struct/CustomNavigationSpatialContext.h"
#include "Data/Struct/CustomNavigationSpatialScratch.h"
#include "Data/Struct/CustomNavigationSpatialStart.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
#include "Detour/DetourNavMeshQuery.h"
THIRD_PARTY_INCLUDES_END

using namespace CustomNavRecast;

FCustomNavRaycastResult FCustomNavSpatialQuery::Raycast(
	const FCustomNavRegionMesh& Mesh, const FCustomNavRaycastRequest& Request)
{
	check(Request.IsValid());
	check(Mesh.DetourMesh.IsValid());
	FCustomNavRaycastResult Result;
	FCustomNavSpatialContext Context;
	FillContext(Mesh, Request.Filter, Context);
	FVector LocalStart;
	FVector LocalEnd;
	if (!ConvertPoint(Request.Start.Location, Context.Origin, LocalStart)
		|| !ConvertPoint(Request.End, Context.Origin, LocalEnd))
	{
		Result.Status = ECustomNavQueryStatus::InvalidInput;
		return Result;
	}
	Result.Revision = Mesh.Revision;
	if (!AttachQuery(*Mesh.DetourMesh, FCustomNavReachabilityLimits::MinSearchNodes))
	{
		Result.Status = ECustomNavQueryStatus::QueryFailed;
		return Result;
	}
	Context.Query = Query.Get();
	FCustomNavSpatialStart Start;
	Result.Status = ResolveStart(Context, Request.Start, LocalStart, Start);
	if (Result.Status != ECustomNavQueryStatus::None)
	{
		return Result;
	}
	Result.Status = TraceRay(Context, Start, LocalEnd, Request.MaxVisitedPolygons, Result);
	return Result;
}

ECustomNavQueryStatus FCustomNavSpatialQuery::TraceRay(const FCustomNavSpatialContext& Context,
	const FCustomNavSpatialStart& Start, const FVector& End, const int32 MaxVisitedPolygons,
	FCustomNavRaycastResult& OutResult)
{
	FVector3f Origin = FVector3f::ZeroVector;
	// raycast first clips the ray against the start polygon and fails on a start rounding left outside an edge.
	if (dtStatusFailed(Context.Query->closestPointInsidePoly(Start.Ref, &Start.Point.X, &Origin.X)))
	{
		return ECustomNavQueryStatus::QueryFailed;
	}
	TArray<dtPolyRef>& Visited = Scratch->Polygons;
	Visited.SetNumUninitialized(MaxVisitedPolygons, EAllowShrinking::No);
	const FVector3f Target(End);
	float HitTime = 0.f;
	FVector3f HitNormal = FVector3f::ZeroVector;
	int32 NumVisited = 0;
	const dtStatus Status = Context.Query->raycast(Start.Ref, &Origin.X, &Target.X, &Context.Filter, &HitTime,
		&HitNormal.X, Visited.GetData(), &NumVisited, MaxVisitedPolygons);
	if (dtStatusFailed(Status) || NumVisited <= 0)
	{
		return ECustomNavQueryStatus::QueryFailed;
	}
	// Past the buffer Detour stops recording polygons, so the last one reached is unknown.
	if (dtStatusDetail(Status, DT_BUFFER_TOO_SMALL))
	{
		return ECustomNavQueryStatus::QueryLimitExceeded;
	}
	const bool bIsBlocked = HitTime != TNumericLimits<float>::Max();
	const FVector3f RayEnd = bIsBlocked ? Origin + (Target - Origin) * HitTime : Target;
	if (!WriteRayEnd(Context, RayEnd, Visited[NumVisited - 1], OutResult))
	{
		return ECustomNavQueryStatus::QueryFailed;
	}
	OutResult.bIsBlocked = bIsBlocked;
	OutResult.Fraction = bIsBlocked ? HitTime : 1.0;
	OutResult.HitNormal = bIsBlocked ? FVector(HitNormal.X, HitNormal.Z, HitNormal.Y) : FVector::ZeroVector;
	OutResult.StartPolygon = MakePolygonRef(Context, Start.Ref);
	return ECustomNavQueryStatus::Success;
}

bool FCustomNavSpatialQuery::WriteRayEnd(const FCustomNavSpatialContext& Context, const FVector3f& Target,
	const FPolygonId EndPolygon, FCustomNavRaycastResult& OutResult)
{
	FVector3f Surface = FVector3f::ZeroVector;
	const dtStatus Status =
		Context.Query->closestPointOnPoly(static_cast<dtPolyRef>(EndPolygon), &Target.X, &Surface.X, nullptr);
	if (dtStatusFailed(Status))
	{
		return false;
	}
	OutResult.Location = ToWorld(Context, FVector(Surface));
	OutResult.EndPolygon = MakePolygonRef(Context, EndPolygon);
	return true;
}
