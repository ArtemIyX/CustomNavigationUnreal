// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Query/CustomNavigationPathQuery.h"
#include "Runtime/CustomNavigationWork.h"

class FCustomNavRuntimeState;
class ICustomNavRuntimeProbe;
struct FCustomNavPathJob;
struct FCustomNavPathResult;

/** Work of the query worker. One unit runs one path query on the mesh that is current when it starts. */
class FCustomNavQueryWork final : public ICustomNavWork
{
public:
	using FProbePtr = TSharedPtr<ICustomNavRuntimeProbe, ESPMode::ThreadSafe>;

	/** @param InState Must outlive this object. */
	FCustomNavQueryWork(FCustomNavRuntimeState& InState, const FProbePtr& InProbe, int32 InWorkerIndex);

	virtual bool RunNext() override;

private:
	[[nodiscard]] FCustomNavPathResult FindPath(const FCustomNavPathJob& Job);

	FCustomNavRuntimeState& State;
	const FProbePtr Probe;
	const int32 WorkerIndex;
	/** Keeps its search buffers from query to query. */
	FCustomNavPathQuery Query;
};
