// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"
#include "HAL/Runnable.h"
#include "Tests/CustomNavigationRuntimeTileClientReport.h"

#if WITH_DEV_AUTOMATION_TESTS

class FAutomationTestBase;
class FCustomNavRuntime;
class FCustomNavRuntimeTestEnv;
struct FCustomNavTileKey;

/**
 * Streams the tiles of a region on a thread that is not the game thread: loads every tile with input it drops at once,
 * polls for the results, finds a route over the loaded tiles and unloads them again. The test blocks the game thread
 * meanwhile, so the client only finishes when nothing needs a world, a tick or a callback.
 */
class FCustomNavRuntimeTileClient final : public FRunnable
{
public:
	explicit FCustomNavRuntimeTileClient(FAutomationTestBase& InTest);

	/** Read it after the thread ended. */
	[[nodiscard]] const FCustomNavRuntimeTileClientReport& GetReport() const { return Report; }

	virtual uint32 Run() override;

private:
	using FWeakChunk = TWeakPtr<const FCustomNavGeometryChunk, ESPMode::ThreadSafe>;

	void LoadAndUnload(const FCustomNavRuntimeTestEnv& Env);
	/** Submits a load with geometry made for it alone, and keeps only weak references to that geometry. */
	[[nodiscard]] FCustomNavRequestHandle SubmitLoad(FCustomNavRuntime& Runtime, const FCustomNavTileKey& Key);
	[[nodiscard]] TArray<FCustomNavRequestHandle> SubmitUnloads(FCustomNavRuntime& Runtime) const;
	[[nodiscard]] bool IsInputAlive() const;
	[[nodiscard]] bool IsInputReleased() const;

	FAutomationTestBase& Test;
	const FVector Center;
	FCustomNavRuntimeTileClientReport Report;
	TArray<FWeakChunk> Input;
};

#endif
