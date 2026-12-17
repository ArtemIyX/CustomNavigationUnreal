// Created by Stalker7274

#include "Query/CustomNavigationSpatialQuery.h"
#include "Data/CustomNavigationConstants.h"
#include "Data/Enums/CustomNavigationQueryStatus.h"
#include "Data/Struct/CustomNavigationAreaFilter.h"
#include "Data/Struct/CustomNavigationPolygonRef.h"
#include "Data/Struct/CustomNavigationQueryStart.h"
#include "Data/Struct/CustomNavigationRegionMesh.h"
#include "Data/Struct/CustomNavigationSpatialContext.h"
#include "Data/Struct/CustomNavigationSpatialScratch.h"
#include "Data/Struct/CustomNavigationSpatialStart.h"
#include "Query/CustomNavigationDetourMesh.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
#include "Detour/DetourNavMeshQuery.h"
#include "Detour/DetourNode.h"
THIRD_PARTY_INCLUDES_END

using namespace CustomNavRecast;

FCustomNavSpatialQuery::FCustomNavSpatialQuery()
	: Query(dtAllocNavMeshQuery())
	, Scratch(MakeUnique<FCustomNavSpatialScratch>())
{
}

FCustomNavSpatialQuery::~FCustomNavSpatialQuery() = default;

bool FCustomNavSpatialQuery::AttachQuery(const FCustomNavDetourMesh& Mesh, const int32 MinPoolNodes)
{
	if (!Query.IsValid())
	{
		Query.Reset(dtAllocNavMeshQuery());
	}
	if (!Query.IsValid())
	{
		return false;
	}
	const dtNodePool* const NodePool = Query->getNodePool();
	const int32 PoolNodes = NodePool != nullptr ? NodePool->getMaxNodes() : 0;
	// A larger pool is kept: findPolysWithinCost caps its own search, and projections and raycasts use no pool.
	if (PoolNodes >= MinPoolNodes && Query->getAttachedNavMesh() == &Mesh.GetNavMesh())
	{
		return true;
	}
	if (dtStatusSucceed(Query->init(&Mesh.GetNavMesh(), FMath::Max(PoolNodes, MinPoolNodes))))
	{
		return true;
	}
	// A failed init can leave the query attached with part of its storage, which the check above would trust next time.
	Query.Reset();
	return false;
}

void FCustomNavSpatialQuery::FillContext(
	const FCustomNavRegionMesh& Mesh, const FCustomNavAreaFilter& Filter, FCustomNavSpatialContext& OutContext)
{
	OutContext.Filter.setIncludeFlags(FCustomNavDetourMesh::WalkablePolyFlag);
	OutContext.Filter.setExcludeAreas(Filter.ExcludedAreas);
	OutContext.Origin = Mesh.DetourMesh->GetOrigin();
	OutContext.Revision = Mesh.Revision;
}

bool FCustomNavSpatialQuery::ConvertPoint(const FVector& World, const FVector& Origin, FVector& OutLocal)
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

FVector FCustomNavSpatialQuery::ToWorld(const FCustomNavSpatialContext& Context, const FVector& Local)
{
	return Context.Origin + FVector(Local.X, Local.Z, Local.Y);
}

FCustomNavPolygonRef FCustomNavSpatialQuery::MakePolygonRef(
	const FCustomNavSpatialContext& Context, const FPolygonId Polygon)
{
	FCustomNavPolygonRef Ref;
	Ref.Revision = Context.Revision;
	Ref.Polygon = Polygon;
	return Ref;
}

FCustomNavSpatialQuery::FAreaId FCustomNavSpatialQuery::GetArea(
	const FCustomNavSpatialContext& Context, const FPolygonId Polygon)
{
	const dtMeshTile* Tile = nullptr;
	const dtPoly* Poly = nullptr;
	const dtStatus Status =
		Context.Query->getAttachedNavMesh()->getTileAndPolyByRef(static_cast<dtPolyRef>(Polygon), &Tile, &Poly);
	if (!ensure(dtStatusSucceed(Status)))
	{
		return CustomNavigation::Area::Null;
	}
	return Poly->getArea();
}

ECustomNavQueryStatus FCustomNavSpatialQuery::FindNearest(const FCustomNavSpatialContext& Context,
	const FVector& Center, const FVector& Extent, FCustomNavSpatialStart& OutHit)
{
	const double CenterValues[] = {Center.X, Center.Y, Center.Z};
	const double ExtentValues[] = {Extent.X, Extent.Z, Extent.Y};
	double PrecisePoint[3] = {};
	// Every tile is searched, so a box across a seam finds the nearest surface on either side.
	const dtStatus Status = Context.Query->findNearestPolyPrecise(
		CenterValues, ExtentValues, &Context.Filter, &OutHit.Ref, PrecisePoint, &OutHit.Point.X);
	if (dtStatusFailed(Status))
	{
		return ECustomNavQueryStatus::QueryFailed;
	}
	if (OutHit.Ref == 0)
	{
		return ECustomNavQueryStatus::NoSurface;
	}
	OutHit.PrecisePoint = FVector(PrecisePoint[0], PrecisePoint[1], PrecisePoint[2]);
	return ECustomNavQueryStatus::None;
}

ECustomNavQueryStatus FCustomNavSpatialQuery::ResolveStart(const FCustomNavSpatialContext& Context,
	const FCustomNavQueryStart& Start, const FVector& Local, FCustomNavSpatialStart& OutStart)
{
	if (Start.Polygon.IsSet())
	{
		return ResolveStartPolygon(Context, Start.Polygon, Local, OutStart);
	}
	return FindNearest(Context, Local, Start.ProjectionExtent, OutStart);
}

ECustomNavQueryStatus FCustomNavSpatialQuery::ResolveStartPolygon(const FCustomNavSpatialContext& Context,
	const FCustomNavPolygonRef& Polygon, const FVector& Local, FCustomNavSpatialStart& OutStart)
{
	// Ids are reused by every publication, so an id of another revision may name an unrelated polygon.
	constexpr FPolygonId MaxPolygonId = TNumericLimits<dtPolyRef>::Max();
	if (Polygon.Revision != Context.Revision || Polygon.Polygon > MaxPolygonId)
	{
		return ECustomNavQueryStatus::InvalidStart;
	}
	const dtPolyRef Ref = static_cast<dtPolyRef>(Polygon.Polygon);
	if (!Context.Query->isValidPolyRef(Ref, &Context.Filter))
	{
		return ECustomNavQueryStatus::InvalidStart;
	}
	const FVector3f Position(Local);
	const dtStatus Status = Context.Query->closestPointOnPoly(Ref, &Position.X, &OutStart.Point.X, nullptr);
	if (dtStatusFailed(Status))
	{
		return ECustomNavQueryStatus::QueryFailed;
	}
	OutStart.Ref = Ref;
	OutStart.PrecisePoint = FVector(OutStart.Point);
	return ECustomNavQueryStatus::None;
}
