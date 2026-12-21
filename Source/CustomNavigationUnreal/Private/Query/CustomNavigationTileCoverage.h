// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationQueryStatus.h"

struct FCustomNavPathRequest;
struct FCustomNavPathResult;
struct FCustomNavProjectionRequest;
struct FCustomNavProjectionResult;
struct FCustomNavQueryStart;
struct FCustomNavRaycastRequest;
struct FCustomNavRaycastResult;
struct FCustomNavReachabilityRequest;
struct FCustomNavReachabilityResult;
struct FCustomNavRegionMesh;

/**
 * Tells a query that found no surface because the tiles around its point are not loaded from one that found none on
 * loaded tiles. Only caller-driven regions have tiles that are not part of their mesh; other results stay as they are.
 */
class FCustomNavTileCoverage
{
public:
	static void ClassifyPath(
		const FCustomNavRegionMesh& Mesh, const FCustomNavPathRequest& Request, FCustomNavPathResult& Result);
	static void ClassifyProjection(const FCustomNavRegionMesh& Mesh, const FCustomNavProjectionRequest& Request,
		FCustomNavProjectionResult& Result);
	static void ClassifyRaycast(
		const FCustomNavRegionMesh& Mesh, const FCustomNavRaycastRequest& Request, FCustomNavRaycastResult& Result);
	static void ClassifyReachability(const FCustomNavRegionMesh& Mesh, const FCustomNavReachabilityRequest& Request,
		FCustomNavReachabilityResult& Result);

private:
	/** True when the search box around Point reaches a tile of the grid that the mesh does not hold. */
	[[nodiscard]] static bool ReachesUnloadedTile(
		const FCustomNavRegionMesh& Mesh, const FVector& Point, const FVector& Extent);
	static void ClassifyStart(
		const FCustomNavRegionMesh& Mesh, const FCustomNavQueryStart& Start, ECustomNavQueryStatus& InOutStatus);
};
