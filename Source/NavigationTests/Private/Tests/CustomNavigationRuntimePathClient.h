// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationPathCompletion.h"
#include "Data/Struct/CustomNavigationPathSubmission.h"
#include "HAL/Runnable.h"
#include "Templates/UniquePtr.h"

#if WITH_DEV_AUTOMATION_TESTS

class FAutomationTestBase;
class FCustomNavRuntime;
class FRunnableThread;

/** A thread that keeps asking for the same route and collects the results while other threads use the runtime too. */
class FCustomNavRuntimePathClient final : public FRunnable
{
public:
	/** @param InRuntime Must outlive this object. */
	FCustomNavRuntimePathClient(FCustomNavRuntime& InRuntime, const FCustomNavPathSubmission& InSubmission);
	virtual ~FCustomNavRuntimePathClient() override;

	[[nodiscard]] bool Start();
	void Join();

	/** Expects one result per accepted query and no route of a revision that was already replaced. Call Join before. */
	void TestResults(FAutomationTestBase& Test, const FString& What) const;
	[[nodiscard]] int32 GetNumRoutes() const;
	[[nodiscard]] int32 GetNumQueries() const { return NumQueries; }

	virtual uint32 Run() override;

private:
	static constexpr int32 NumQueries = 2000;
	/** More than one, so queries of this client wait in the queue while the region changes. */
	static constexpr int32 MaxPending = 16;
	static constexpr double TimeoutSeconds = 60.0;

	void Submit();
	void Collect();

	FCustomNavRuntime& Runtime;
	const FCustomNavPathSubmission Submission;
	TUniquePtr<FRunnableThread> Thread;
	TArray<FCustomNavRequestHandle> Accepted;
	TArray<FCustomNavRequestHandle> Pending;
	TArray<FCustomNavPathCompletion> Completions;
	int32 NumOutdatedRoutes = 0;
};

#endif
