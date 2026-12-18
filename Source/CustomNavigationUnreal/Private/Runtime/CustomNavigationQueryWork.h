// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationQueryResult.h"
#include "Query/CustomNavigationPathQuery.h"
#include "Query/CustomNavigationSpatialQuery.h"
#include "Runtime/CustomNavigationWork.h"

class FCustomNavRuntimeState;
class ICustomNavRuntimeProbe;
struct FCustomNavPathRequest;
struct FCustomNavProjectionRequest;
struct FCustomNavQueryJob;
struct FCustomNavRaycastRequest;
struct FCustomNavReachabilityRequest;
struct FCustomNavRegionMesh;

/** Work of the query workers. One unit runs one query of any kind on the mesh that is current when it starts. */
class FCustomNavQueryWork final : public ICustomNavWork
{
public:
	using FProbePtr = TSharedPtr<ICustomNavRuntimeProbe, ESPMode::ThreadSafe>;

	/** @param InState Must outlive this object. */
	FCustomNavQueryWork(FCustomNavRuntimeState& InState, const FProbePtr& InProbe, int32 InWorkerIndex);

	virtual bool RunNext() override;

private:
	[[nodiscard]] FCustomNavQueryResult RunQuery(const FCustomNavQueryJob& Job);
	[[nodiscard]] FCustomNavQueryResult FindPath(
		const FCustomNavRegionMesh& Mesh, const FCustomNavPathRequest& Request);
	[[nodiscard]] FCustomNavQueryResult Project(
		const FCustomNavRegionMesh& Mesh, const FCustomNavProjectionRequest& Request);
	[[nodiscard]] FCustomNavQueryResult Raycast(
		const FCustomNavRegionMesh& Mesh, const FCustomNavRaycastRequest& Request);
	[[nodiscard]] FCustomNavQueryResult FindReachable(
		const FCustomNavRegionMesh& Mesh, const FCustomNavReachabilityRequest& Request);

	FCustomNavRuntimeState& State;
	const FProbePtr Probe;
	const int32 WorkerIndex;
	/** Both keep their search buffers from query to query. */
	FCustomNavPathQuery PathQuery;
	FCustomNavSpatialQuery SpatialQuery;
};
