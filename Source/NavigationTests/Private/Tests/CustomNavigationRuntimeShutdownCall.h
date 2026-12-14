// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "HAL/Runnable.h"
#include "Templates/UniquePtr.h"
#include <atomic>

#if WITH_DEV_AUTOMATION_TESTS

class FCustomNavRuntime;
class FRunnableThread;

/** Calls Shutdown on its own thread, so a test can look at the runtime while the call waits for a held worker. */
class FCustomNavRuntimeShutdownCall final : public FRunnable
{
public:
	/** @param InRuntime Must outlive this object. */
	explicit FCustomNavRuntimeShutdownCall(FCustomNavRuntime& InRuntime);
	virtual ~FCustomNavRuntimeShutdownCall() override;

	[[nodiscard]] bool Start();
	[[nodiscard]] bool HasReturned() const { return bHasReturned.load(); }
	void Join();

	virtual uint32 Run() override;

private:
	FCustomNavRuntime& Runtime;
	TUniquePtr<FRunnableThread> Thread;
	std::atomic<bool> bHasReturned{false};
};

#endif
