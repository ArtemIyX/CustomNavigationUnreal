// Created by Stalker7274

#include "Query/CustomNavigationSpatialQuery.h"
#include "Data/Struct/CustomNavigationProjectionRequest.h"
#include "Data/Struct/CustomNavigationProjectionResult.h"
#include "Data/Struct/CustomNavigationReachabilityLimits.h"
#include "Data/Struct/CustomNavigationRegionMesh.h"
#include "Data/Struct/CustomNavigationSpatialContext.h"
#include "Data/Struct/CustomNavigationSpatialStart.h"

FCustomNavProjectionResult FCustomNavSpatialQuery::Project(
	const FCustomNavRegionMesh& Mesh, const FCustomNavProjectionRequest& Request)
{
	check(Request.IsValid());
	check(Mesh.DetourMesh.IsValid());
	FCustomNavProjectionResult Result;
	FCustomNavSpatialContext Context;
	FillContext(Mesh, Request.Filter, Context);
	FVector Center;
	if (!ConvertPoint(Request.Point, Context.Origin, Center))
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
	FCustomNavSpatialStart Hit;
	Result.Status = FindNearest(Context, Center, Request.Extent, Hit);
	if (Result.Status != ECustomNavQueryStatus::None)
	{
		return Result;
	}
	Result.Status = ECustomNavQueryStatus::Success;
	Result.Location = ToWorld(Context, Hit.PrecisePoint);
	Result.Polygon = MakePolygonRef(Context, Hit.Ref);
	Result.Area = GetArea(Context, Hit.Ref);
	return Result;
}
