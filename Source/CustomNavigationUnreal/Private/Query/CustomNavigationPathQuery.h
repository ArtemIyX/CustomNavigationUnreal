// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Templates/UniquePtr.h"
#include "Data/Struct/CustomNavigationDetourQueryDeleter.h"

class FCustomNavDetourMesh;
struct FCustomNavPathEndpoint;
struct FCustomNavPathQueryState;
struct FCustomNavPathRequest;
struct FCustomNavPathResult;
enum class ECustomNavPathStatus : uint8;

namespace CustomNavRecast
{
class dtNavMeshQuery;
}

/**
 * Runs path queries on Detour navmeshes. Keeps one Detour query object and reuses its node pool while the node limit
 * stays the same or grows, so one instance serves one thread at a time; the world subsystem uses its instance on the
 * game thread only.
 */
class FCustomNavPathQuery
{
public:
	FCustomNavPathQuery();
	~FCustomNavPathQuery();

	FCustomNavPathQuery(const FCustomNavPathQuery&) = delete;
	FCustomNavPathQuery& operator=(const FCustomNavPathQuery&) = delete;

	/**
	 * Searches Mesh for a route between the request's endpoints. The request must be valid (FCustomNavPathRequest::IsValid).
	 * Fills the status and waypoints; the revision is up to the caller, which knows what the mesh belongs to.
	 */
	[[nodiscard]] FCustomNavPathResult FindPath(const FCustomNavDetourMesh& Mesh, const FCustomNavPathRequest& Request);

private:
	using FQueryPtr = TUniquePtr<CustomNavRecast::dtNavMeshQuery, FCustomNavDetourQueryDeleter>;

	/** Binds the query to Mesh with a node pool of exactly MaxSearchNodes; a larger pool from an earlier query is dropped. */
	[[nodiscard]] bool PrepareQuery(const FCustomNavDetourMesh& Mesh, int32 MaxSearchNodes);
	[[nodiscard]] bool HasLargerNodePool(int32 MaxSearchNodes) const;
	[[nodiscard]] static bool FillState(
		const FCustomNavDetourMesh& Mesh, const FCustomNavPathRequest& Request, FCustomNavPathQueryState& OutState);
	[[nodiscard]] static bool ConvertEndpoint(const FVector& World, const FVector& Origin, FVector& OutLocal);

	/** Each step returns None when the query goes on, or the final status. */
	[[nodiscard]] static ECustomNavPathStatus RunSteps(FCustomNavPathQueryState& State, TArray<FVector>& OutWaypoints);
	[[nodiscard]] static ECustomNavPathStatus ProjectEndpoints(FCustomNavPathQueryState& State);
	/** False when Detour fails; an endpoint off the navmesh succeeds with Ref left at 0. */
	[[nodiscard]] static bool ProjectEndpoint(const FCustomNavPathQueryState& State, FCustomNavPathEndpoint& Endpoint);
	[[nodiscard]] static ECustomNavPathStatus FindCorridor(FCustomNavPathQueryState& State);
	[[nodiscard]] static ECustomNavPathStatus FindWaypoints(
		const FCustomNavPathQueryState& State, TArray<FVector>& OutWaypoints);
	[[nodiscard]] static bool WriteWaypoints(
		const FCustomNavPathQueryState& State, TConstArrayView<FVector3f> Points, TArray<FVector>& OutWaypoints);

	FQueryPtr Query;
};
