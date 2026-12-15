#pragma once

#include "Runtime/CustomNavigationQueryWork.h"
#include "Runtime/CustomNavigationWorkerThread.h"

/** Owns the query state and the thread that exclusively uses it. */
class FCustomNavQueryWorker
{
public:
	FCustomNavQueryWorker(FCustomNavRuntimeState& State, const FCustomNavQueryWork::FProbePtr& Probe, int32 WorkerIndex)
		: Work(State, Probe, WorkerIndex)
		, Thread(Work)
	{
	}

private:
	FCustomNavQueryWork Work;

public:
	FCustomNavWorkerThread Thread;
};
