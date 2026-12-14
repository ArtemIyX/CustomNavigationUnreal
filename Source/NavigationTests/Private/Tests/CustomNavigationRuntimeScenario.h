// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "HAL/Runnable.h"
#include "Tests/CustomNavigationRuntimeScenarioReport.h"

#if WITH_DEV_AUTOMATION_TESTS

class FAutomationTestBase;
class FCustomNavRuntimeTestEnv;

/**
 * The whole life of a runtime on a thread that is not the game thread: create it, build a region, find a route, rebuild a
 * tile that blocks the route, find the next route and destroy it. The test blocks the game thread meanwhile, so the
 * scenario only finishes when nothing needs a world, a tick or a callback.
 */
class FCustomNavRuntimeScenario final : public FRunnable
{
public:
	explicit FCustomNavRuntimeScenario(FAutomationTestBase& InTest);

	/** Read it after the thread ended. */
	[[nodiscard]] const FCustomNavRuntimeScenarioReport& GetReport() const { return Report; }

	virtual uint32 Run() override;

private:
	void BuildAndEdit(const FCustomNavRuntimeTestEnv& Env);

	FAutomationTestBase& Test;
	FCustomNavRuntimeScenarioReport Report;
};

#endif
