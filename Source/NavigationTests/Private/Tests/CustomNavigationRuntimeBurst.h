// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"
#include "Data/Struct/CustomNavigationRuntimeConfig.h"
#include "Data/Struct/CustomNavigationSubmitResult.h"

#if WITH_DEV_AUTOMATION_TESTS

class FAutomationTestBase;
class FCustomNavRuntime;

/** Counts the answers to a burst of submissions and checks the limits of the runtime after every one of them. */
class FCustomNavRuntimeBurst
{
public:
	static constexpr int32 NumSubmissions = 10000;

	/** @param InRuntime Must outlive this object. */
	FCustomNavRuntimeBurst(const FCustomNavRuntime& InRuntime, const FCustomNavRuntimeConfig& InConfig);

	void Add(const FCustomNavSubmitResult& Result);

	[[nodiscard]] const TArray<FCustomNavRequestHandle>& GetAccepted() const { return Accepted; }
	/** Expects every submission to be accepted or refused with QueueFull, both to happen, and no limit to be exceeded. */
	void TestAnswers(FAutomationTestBase& Test, const FString& What) const;

	/** Expects exactly one result per handle: none is missing, unknown or delivered twice. */
	template <typename CompletionType>
	static void TestOneResultEach(FAutomationTestBase& Test, const FString& What,
		const TArray<FCustomNavRequestHandle>& Handles, const TArray<CompletionType>& Completions)
	{
		TArray<FCustomNavRequestHandle> Delivered;
		Delivered.Reserve(Completions.Num());
		for (const CompletionType& Completion : Completions)
		{
			Delivered.Add(Completion.Handle);
		}
		TestSameHandles(Test, What, Handles, Delivered);
	}

private:
	static void TestSameHandles(FAutomationTestBase& Test, const FString& What,
		const TArray<FCustomNavRequestHandle>& Expected, const TArray<FCustomNavRequestHandle>& Delivered);

	const FCustomNavRuntime& Runtime;
	const FCustomNavRuntimeConfig Config;
	TArray<FCustomNavRequestHandle> Accepted;
	int32 NumQueueFull = 0;
	int32 NumOtherAnswers = 0;
	int32 NumLimitsExceeded = 0;
};

#endif
