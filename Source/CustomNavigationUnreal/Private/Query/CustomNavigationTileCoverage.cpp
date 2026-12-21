// Created by Stalker7274

#include "Query/CustomNavigationTileCoverage.h"
#include "Data/Struct/CustomNavigationPathRequest.h"
#include "Data/Struct/CustomNavigationPathResult.h"
#include "Data/Struct/CustomNavigationProjectionRequest.h"
#include "Data/Struct/CustomNavigationProjectionResult.h"
#include "Data/Struct/CustomNavigationQueryStart.h"
#include "Data/Struct/CustomNavigationRaycastRequest.h"
#include "Data/Struct/CustomNavigationRaycastResult.h"
#include "Data/Struct/CustomNavigationReachabilityRequest.h"
#include "Data/Struct/CustomNavigationReachabilityResult.h"
#include "Data/Struct/CustomNavigationRegionMesh.h"

void FCustomNavTileCoverage::ClassifyPath(
	const FCustomNavRegionMesh& Mesh, const FCustomNavPathRequest& Request, FCustomNavPathResult& Result)
{
	if (Result.Status == ECustomNavPathStatus::StartOffMesh
		&& ReachesUnloadedTile(Mesh, Request.Start, Request.ProjectionExtent))
	{
		Result.Status = ECustomNavPathStatus::StartUnloaded;
	}
	else if (Result.Status == ECustomNavPathStatus::GoalOffMesh
			 && ReachesUnloadedTile(Mesh, Request.Goal, Request.ProjectionExtent))
	{
		Result.Status = ECustomNavPathStatus::GoalUnloaded;
	}
}

void FCustomNavTileCoverage::ClassifyProjection(
	const FCustomNavRegionMesh& Mesh, const FCustomNavProjectionRequest& Request, FCustomNavProjectionResult& Result)
{
	if (Result.Status == ECustomNavQueryStatus::NoSurface && ReachesUnloadedTile(Mesh, Request.Point, Request.Extent))
	{
		Result.Status = ECustomNavQueryStatus::Unloaded;
	}
}

void FCustomNavTileCoverage::ClassifyRaycast(
	const FCustomNavRegionMesh& Mesh, const FCustomNavRaycastRequest& Request, FCustomNavRaycastResult& Result)
{
	ClassifyStart(Mesh, Request.Start, Result.Status);
}

void FCustomNavTileCoverage::ClassifyReachability(const FCustomNavRegionMesh& Mesh,
	const FCustomNavReachabilityRequest& Request, FCustomNavReachabilityResult& Result)
{
	ClassifyStart(Mesh, Request.Start, Result.Status);
}

bool FCustomNavTileCoverage::ReachesUnloadedTile(
	const FCustomNavRegionMesh& Mesh, const FVector& Point, const FVector& Extent)
{
	return Mesh.ReachesUnloadedTile(FBox(Point - Extent, Point + Extent));
}

void FCustomNavTileCoverage::ClassifyStart(
	const FCustomNavRegionMesh& Mesh, const FCustomNavQueryStart& Start, ECustomNavQueryStatus& InOutStatus)
{
	if (InOutStatus == ECustomNavQueryStatus::NoSurface
		&& ReachesUnloadedTile(Mesh, Start.Location, Start.ProjectionExtent))
	{
		InOutStatus = ECustomNavQueryStatus::Unloaded;
	}
}
