#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

class FAutomationTestBase;
class FCustomNavRuntime;
struct FCustomNavPathSubmission;
struct FCustomNavRegionBuildRequest;
struct FCustomNavSubmitResult;

class FCustomNavRuntimeBenchmark
{
public:
	explicit FCustomNavRuntimeBenchmark(FAutomationTestBase& InTest);
	[[nodiscard]] bool Run();
	[[nodiscard]] static FCustomNavRegionBuildRequest MakeScene(int32 Side);

private:
	static constexpr int32 Warmup = 4;
	static constexpr int32 BuildSamples = 40;
	static constexpr int32 SingleSamples = 500;
	static constexpr int32 BurstSamples = 24;
	static constexpr int32 BurstSize = 1024;
	static constexpr double TimeoutSeconds = 30.0;

	[[nodiscard]] bool RunScene(int32 Side);
	[[nodiscard]] bool RunBuilds(FCustomNavRuntime& Runtime, const FCustomNavRegionBuildRequest& Region);
	[[nodiscard]] bool RecordBuild(FCustomNavRuntime& Runtime, const FCustomNavSubmitResult& Submission, double Start,
		int32 RebuiltTiles, bool bIsEdit, bool bRecord);
	[[nodiscard]] bool RunPaths(FCustomNavRuntime& Runtime, const FCustomNavPathSubmission& Path, bool bIsBurst);
	[[nodiscard]] bool MeasurePaths(
		FCustomNavRuntime& Runtime, const FCustomNavPathSubmission& Path, int32 NumPaths, bool bRecord);

	[[nodiscard]] static double Milliseconds(double Start, double End);
	[[nodiscard]] static double Percentile(const TArray<double>& Sorted, double Fraction);
	void AddMetric(FName Metric, double Sample);
	void Report(int32 Side);

	FAutomationTestBase& Test;
	TMap<FName, TArray<double>> Samples;
};

#endif
