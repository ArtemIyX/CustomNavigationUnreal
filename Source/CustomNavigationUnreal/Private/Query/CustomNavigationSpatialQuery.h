// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Templates/UniquePtr.h"
#include "Data/Struct/CustomNavigationDetourQueryDeleter.h"

class FCustomNavDetourMesh;
struct FCustomNavAreaCost;
struct FCustomNavAreaFilter;
struct FCustomNavPolygonRef;
struct FCustomNavProjectionRequest;
struct FCustomNavProjectionResult;
struct FCustomNavQueryStart;
struct FCustomNavRaycastRequest;
struct FCustomNavRaycastResult;
struct FCustomNavReachabilityRequest;
struct FCustomNavReachabilityResult;
struct FCustomNavRegionMesh;
struct FCustomNavSpatialContext;
struct FCustomNavSpatialScratch;
struct FCustomNavSpatialStart;
enum class ECustomNavQueryStatus : uint8;

namespace CustomNavRecast
{
class dtNavMeshQuery;
}

/**
 * Runs projections, raycasts and reachability searches on the Detour navmesh of a published mesh. Keeps one Detour query
 * object and its output buffers from query to query, so one instance serves one thread at a time. Requests must be valid
 * (their IsValid); the mesh must hold a Detour navmesh. Every result that used the mesh carries its revision.
 */
class FCustomNavSpatialQuery
{
public:
	FCustomNavSpatialQuery();
	~FCustomNavSpatialQuery();

	FCustomNavSpatialQuery(const FCustomNavSpatialQuery&) = delete;
	FCustomNavSpatialQuery& operator=(const FCustomNavSpatialQuery&) = delete;

	[[nodiscard]] FCustomNavProjectionResult Project(
		const FCustomNavRegionMesh& Mesh, const FCustomNavProjectionRequest& Request);
	[[nodiscard]] FCustomNavRaycastResult Raycast(
		const FCustomNavRegionMesh& Mesh, const FCustomNavRaycastRequest& Request);
	[[nodiscard]] FCustomNavReachabilityResult FindReachable(
		const FCustomNavRegionMesh& Mesh, const FCustomNavReachabilityRequest& Request);

private:
	using FQueryPtr = TUniquePtr<CustomNavRecast::dtNavMeshQuery, FCustomNavDetourQueryDeleter>;
	using FPolygonId = uint64;
	using FAreaId = uint8;

	/** Attaches the query to Mesh with a node pool of at least MinPoolNodes; the pool only grows. */
	[[nodiscard]] bool AttachQuery(const FCustomNavDetourMesh& Mesh, int32 MinPoolNodes);
	static void FillContext(
		const FCustomNavRegionMesh& Mesh, const FCustomNavAreaFilter& Filter, FCustomNavSpatialContext& OutContext);
	[[nodiscard]] static bool ConvertPoint(const FVector& World, const FVector& Origin, FVector& OutLocal);
	[[nodiscard]] static FVector ToWorld(const FCustomNavSpatialContext& Context, const FVector& Local);
	[[nodiscard]] static FCustomNavPolygonRef MakePolygonRef(
		const FCustomNavSpatialContext& Context, FPolygonId Polygon);
	[[nodiscard]] static FAreaId GetArea(const FCustomNavSpatialContext& Context, FPolygonId Polygon);

	/** Each step returns None when the query goes on, or the final status. */
	[[nodiscard]] static ECustomNavQueryStatus FindNearest(const FCustomNavSpatialContext& Context,
		const FVector& Center, const FVector& Extent, FCustomNavSpatialStart& OutHit);
	/** Local is the start's Location already converted to the Recast frame. */
	[[nodiscard]] static ECustomNavQueryStatus ResolveStart(const FCustomNavSpatialContext& Context,
		const FCustomNavQueryStart& Start, const FVector& Local, FCustomNavSpatialStart& OutStart);
	[[nodiscard]] static ECustomNavQueryStatus ResolveStartPolygon(const FCustomNavSpatialContext& Context,
		const FCustomNavPolygonRef& Polygon, const FVector& Local, FCustomNavSpatialStart& OutStart);

	[[nodiscard]] ECustomNavQueryStatus TraceRay(const FCustomNavSpatialContext& Context,
		const FCustomNavSpatialStart& Start, const FVector& End, int32 MaxVisitedPolygons,
		FCustomNavRaycastResult& OutResult);
	[[nodiscard]] static bool WriteRayEnd(const FCustomNavSpatialContext& Context, const FVector3f& Target,
		FPolygonId EndPolygon, FCustomNavRaycastResult& OutResult);

	static void SetAreaCosts(TConstArrayView<FCustomNavAreaCost> AreaCosts, FCustomNavSpatialContext& OutContext);
	[[nodiscard]] ECustomNavQueryStatus SearchReachable(const FCustomNavSpatialContext& Context,
		const FCustomNavSpatialStart& Start, const FCustomNavReachabilityRequest& Request,
		FCustomNavReachabilityResult& OutResult);
	void WriteReachable(
		const FCustomNavSpatialContext& Context, int32 Count, FCustomNavReachabilityResult& OutResult) const;

	FQueryPtr Query;
	TUniquePtr<FCustomNavSpatialScratch> Scratch;
};
