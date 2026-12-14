// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeBurst.h"
#include "Misc/AutomationTest.h"
#include "Runtime/CustomNavigationRuntime.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavRuntimeBurst::FCustomNavRuntimeBurst(
	const FCustomNavRuntime& InRuntime, const FCustomNavRuntimeConfig& InConfig)
	: Runtime(InRuntime)
	, Config(InConfig)
{
}

void FCustomNavRuntimeBurst::Add(const FCustomNavSubmitResult& Result)
{
	if (Result.IsAccepted())
	{
		Accepted.Add(Result.Handle);
	}
	else if (Result.Status == ECustomNavSubmitStatus::QueueFull)
	{
		++NumQueueFull;
	}
	else
	{
		++NumOtherAnswers;
	}
	const FCustomNavRuntimeStats Stats = Runtime.GetStats();
	const bool bIsWithinPathLimits =
		Stats.NumPathRequests <= Config.MaxPathRequests && Stats.PathResultBytes <= Config.MaxPathResultBytes;
	const bool bIsWithinBuildLimits =
		Stats.NumBuildRequests <= Config.MaxBuildRequests && Stats.GeometryBytes <= Config.MaxGeometryBytes;
	NumLimitsExceeded += bIsWithinPathLimits && bIsWithinBuildLimits ? 0 : 1;
}

void FCustomNavRuntimeBurst::TestAnswers(FAutomationTestBase& Test, const FString& What) const
{
	Test.TestTrue(FString::Printf(TEXT("%s: some are accepted"), *What), Accepted.Num() > 0);
	Test.TestTrue(FString::Printf(TEXT("%s: some are refused"), *What), NumQueueFull > 0);
	Test.TestEqual(FString::Printf(TEXT("%s: no other answer"), *What), NumOtherAnswers, 0);
	Test.TestEqual(FString::Printf(TEXT("%s: limits exceeded"), *What), NumLimitsExceeded, 0);
	Test.AddInfo(FString::Printf(TEXT("%s: %d submissions accepted, %d refused"), *What, Accepted.Num(), NumQueueFull));
}

void FCustomNavRuntimeBurst::TestSameHandles(FAutomationTestBase& Test, const FString& What,
	const TArray<FCustomNavRequestHandle>& Expected, const TArray<FCustomNavRequestHandle>& Delivered)
{
	const TSet<FCustomNavRequestHandle> ExpectedSet(Expected);
	const TSet<FCustomNavRequestHandle> DeliveredSet(Delivered);
	Test.TestEqual(FString::Printf(TEXT("%s: results"), *What), Delivered.Num(), Expected.Num());
	Test.TestEqual(FString::Printf(TEXT("%s: different results"), *What), DeliveredSet.Num(), Delivered.Num());
	Test.TestEqual(FString::Printf(TEXT("%s: results of submitted requests"), *What),
		ExpectedSet.Intersect(DeliveredSet).Num(), ExpectedSet.Num());
}

#endif
