// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeShutdownCall.h"
#include "HAL/RunnableThread.h"
#include "Runtime/CustomNavigationRuntime.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavRuntimeShutdownCall::FCustomNavRuntimeShutdownCall(FCustomNavRuntime& InRuntime)
	: Runtime(InRuntime)
{
}

FCustomNavRuntimeShutdownCall::~FCustomNavRuntimeShutdownCall()
{
	Join();
}

bool FCustomNavRuntimeShutdownCall::Start()
{
	Thread.Reset(FRunnableThread::Create(this, TEXT("CustomNavRuntimeShutdownCall")));
	return Thread.IsValid();
}

void FCustomNavRuntimeShutdownCall::Join()
{
	if (Thread.IsValid())
	{
		Thread->WaitForCompletion();
		Thread.Reset();
	}
}

uint32 FCustomNavRuntimeShutdownCall::Run()
{
	Runtime.Shutdown();
	bHasReturned.store(true);
	return 0;
}

#endif
