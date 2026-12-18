// Created by Stalker7274

#include "Query/CustomNavigationSpatialQuery.h"
#include "Data/Struct/CustomNavigationReachabilityRequest.h"
#include "Data/Struct/CustomNavigationReachabilityResult.h"
#include "Data/Struct/CustomNavigationRegionMesh.h"
#include "Data/Struct/CustomNavigationSpatialContext.h"
#include "Data/Struct/CustomNavigationSpatialScratch.h"
#include "Data/Struct/CustomNavigationSpatialStart.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
#include "Detour/DetourNavMeshQuery.h"
THIRD_PARTY_INCLUDES_END

using namespace CustomNavRecast;

FCustomNavReachabilityResult FCustomNavSpatialQuery::FindReachable(
	const FCustomNavRegionMesh& Mesh, const FCustomNavReachabilityRequest& Request)
{
	check(Request.IsValid());
	check(Mesh.DetourMesh.IsValid());
	FCustomNavReachabilityResult Result;
	FCustomNavSpatialContext Context;
	FillContext(Mesh, Request.Filter, Context);
	FVector LocalStart;
	if (!ConvertPoint(Request.Start.Location, Context.Origin, LocalStart))
	{
		Result.Status = ECustomNavQueryStatus::InvalidInput;
		return Result;
	}
	Result.Revision = Mesh.Revision;
	if (!AttachQuery(*Mesh.DetourMesh, Request.Limits.MaxSearchNodes))
	{
		Result.Status = ECustomNavQueryStatus::QueryFailed;
		return Result;
	}
	Context.Query = Query.Get();
	SetAreaCosts(Request.AreaCosts, Context);
	FCustomNavSpatialStart Start;
	Result.Status = ResolveStart(Context, Request.Start, LocalStart, Start);
	if (Result.Status != ECustomNavQueryStatus::None)
	{
		return Result;
	}
	Result.Status = SearchReachable(Context, Start, Request, Result);
	return Result;
}

void FCustomNavSpatialQuery::SetAreaCosts(
	const TConstArrayView<FCustomNavAreaCost> AreaCosts, FCustomNavSpatialContext& OutContext)
{
	for (const FCustomNavAreaCost& AreaCost : AreaCosts)
	{
		OutContext.Filter.setAreaCost(AreaCost.Area, AreaCost.Cost);
	}
}

ECustomNavQueryStatus FCustomNavSpatialQuery::SearchReachable(const FCustomNavSpatialContext& Context,
	const FCustomNavSpatialStart& Start, const FCustomNavReachabilityRequest& Request,
	FCustomNavReachabilityResult& OutResult)
{
	const int32 Capacity = Request.Limits.MaxPolygons;
	Scratch->Polygons.SetNumUninitialized(Capacity, EAllowShrinking::No);
	Scratch->Costs.SetNumUninitialized(Capacity, EAllowShrinking::No);
	Scratch->Points.SetNumUninitialized(Capacity, EAllowShrinking::No);
	dtCostSearchResult Search = {};
	Search.resultRef = Scratch->Polygons.GetData();
	Search.resultCost = Scratch->Costs.GetData();
	Search.resultPos = &Scratch->Points[0].X;
	Search.maxResult = Capacity;
	Search.maxNodes = Request.Limits.MaxSearchNodes;
	const dtStatus Status =
		Context.Query->findPolysWithinCost(Start.Ref, &Start.Point.X, Request.MaxCost, &Context.Filter, &Search);
	const int32 Count = Search.resultCount;
	if (dtStatusFailed(Status) || Count <= 0)
	{
		return ECustomNavQueryStatus::QueryFailed;
	}
	if (dtStatusDetail(Status, DT_OUT_OF_NODES))
	{
		OutResult.Truncation = ECustomNavReachabilityTruncation::SearchLimit;
	}
	else if (dtStatusDetail(Status, DT_BUFFER_TOO_SMALL))
	{
		OutResult.Truncation = ECustomNavReachabilityTruncation::OutputLimit;
	}
	OutResult.StartPolygon = MakePolygonRef(Context, Start.Ref);
	WriteReachable(Context, Count, OutResult);
	return ECustomNavQueryStatus::Success;
}

void FCustomNavSpatialQuery::WriteReachable(
	const FCustomNavSpatialContext& Context, const int32 Count, FCustomNavReachabilityResult& OutResult) const
{
	// An exact allocation keeps the result within the bytes reserved for MaxPolygons.
	OutResult.Polygons.Reserve(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const dtPolyRef Ref = Scratch->Polygons[Index];
		FCustomNavReachablePolygon& Polygon = OutResult.Polygons.AddDefaulted_GetRef();
		Polygon.Polygon = MakePolygonRef(Context, Ref);
		Polygon.Location = ToWorld(Context, FVector(Scratch->Points[Index]));
		Polygon.Cost = Scratch->Costs[Index];
		Polygon.Area = GetArea(Context, Ref);
	}
}
