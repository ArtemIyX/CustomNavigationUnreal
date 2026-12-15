// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "HAL/Event.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "Templates/UniquePtr.h"
#include <atomic>

class ICustomNavWork;

/**
 * Long-lived thread that runs one kind of work and sleeps on an event while there is none. Wake and Stop are safe from
 * any thread, including after this thread has ended. Only an external caller may join it.
 */
class FCustomNavWorkerThread final : public FRunnable
{
public:
	/** @param InWork Must outlive this object; used on the worker thread only. */
	explicit FCustomNavWorkerThread(ICustomNavWork& InWork);
	virtual ~FCustomNavWorkerThread() override;

	FCustomNavWorkerThread(const FCustomNavWorkerThread&) = delete;
	FCustomNavWorkerThread& operator=(const FCustomNavWorkerThread&) = delete;

	/** Returns false when the platform could not create the thread. */
	[[nodiscard]] bool Start(const TCHAR* Name, EThreadPriority Priority);
	/** Call after new work became visible to RunNext. */
	void Wake();
	/** Waits until the thread has ended. Stop must have been requested before. Not thread-safe against itself. */
	void Join();
	[[nodiscard]] static bool IsNavigationWorkerThread();

	// FRunnable
	virtual uint32 Run() override;
	/** Asks the thread to end after the running unit of work. */
	virtual void Stop() override;

private:
	/** Recast and Detour keep their work on the heap; 1 MB leaves plenty of room for their few recursive helpers. */
	static constexpr uint32 StackSize = 1024 * 1024;
	static thread_local const FCustomNavWorkerThread* CurrentWorker;

	ICustomNavWork& Work;
	/** Auto-reset, so a wake-up that arrives while the thread works makes its next wait return at once. */
	FEventRef WakeEvent;
	std::atomic<bool> bIsStopRequested{false};
	TUniquePtr<FRunnableThread> Thread;
};
