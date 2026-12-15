#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Runtime/CustomNavigationRuntime.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

class FCustomNavRuntimePollingExperiment
{
public:
	explicit FCustomNavRuntimePollingExperiment(FAutomationTestBase& InTest)
		: Test(InTest)
	{
	}

	bool Run();
	bool RunWorkerSweep();

private:
	static constexpr int32 EndpointOffsetCount = 32;
	static constexpr int32 BurstSize = EndpointOffsetCount * EndpointOffsetCount;
	static constexpr int32 WarmupRounds = 4;
	static constexpr int32 MeasuredRounds = 24;
	static constexpr double TimeoutSeconds = 30.0;
	static constexpr double EndpointOffsetStep = 4.0;
	static constexpr double MillisecondsPerSecond = 1000.0;
	static constexpr float PacedPollSeconds = 0.001f;

	class FModeSamples
	{
	public:
		FModeSamples(const TCHAR* InLabel, float InPollDelaySeconds, bool bInTailOnly)
			: Label(InLabel)
			, PollDelaySeconds(InPollDelaySeconds)
			, bIsTailOnly(bInTailOnly)
		{
			Milliseconds.Reserve(MeasuredRounds);
		}

		const TCHAR* Label;
		float PollDelaySeconds;
		bool bIsTailOnly;
		TArray<double> Milliseconds;
		int64 Polls = 0;
		int64 Inspections = 0;
	};

	static FCustomNavRegionBuildRequest MakeScene(int32 Side);
	static TArray<FCustomNavPathSubmission> MakePaths(const FCustomNavRegionBuildRequest& Region, bool bVaried);
	bool WaitForBuild(FCustomNavRuntime& Runtime, const FCustomNavRegionBuildRequest& Region) const;
	bool WaitForBuildCompletion(FCustomNavRuntime& Runtime, const FCustomNavSubmitResult& Submitted) const;
	bool RunWorkerSeries(const FCustomNavRegionBuildRequest& Region, bool bIsBuilding);
	bool RunCorpus(FCustomNavRuntime& Runtime, const FCustomNavRegionBuildRequest& Region, int32 Side, bool bVaried);
	bool RunBurst(FCustomNavRuntime& Runtime, const TArray<FCustomNavPathSubmission>& Paths, const FModeSamples& Mode,
		double& OutMilliseconds, int64& OutPolls, int64& OutHandleInspections) const;
	void Report(TArray<double>& Samples, const TCHAR* Mode, const TCHAR* Corpus, int32 Side, int64 Polls,
		int64 HandleInspections) const;

	FAutomationTestBase& Test;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimePollingExperimentTest, "NavigationBenchmarks.PollingExperiment", FCustomNavTileTestEnv::Flags)

bool FCustomNavRuntimePollingExperimentTest::RunTest(const FString& Parameters)
{
	FCustomNavRuntimePollingExperiment Experiment(*this);
	return Experiment.Run();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeWorkerSweepTest, "NavigationBenchmarks.ParallelQueries", FCustomNavTileTestEnv::Flags)

bool FCustomNavRuntimeWorkerSweepTest::RunTest(const FString& Parameters)
{
	FCustomNavRuntimePollingExperiment Experiment(*this);
	return Experiment.RunWorkerSweep();
}

bool FCustomNavRuntimePollingExperiment::RunWorkerSweep()
{
	constexpr int32 LargeSide = 16;
	const FCustomNavRegionBuildRequest Region = MakeScene(LargeSide);
	return RunWorkerSeries(Region, false) && RunWorkerSeries(Region, true);
}

bool FCustomNavRuntimePollingExperiment::RunWorkerSeries(
	const FCustomNavRegionBuildRequest& Region, const bool bIsBuilding)
{
	constexpr int32 WorkerCounts[] = {1, 2, 4};
	constexpr int32 Cases = UE_ARRAY_COUNT(WorkerCounts);
	TArray<TUniquePtr<FCustomNavRuntime>> Runtimes;
	TStaticArray<TArray<double>, Cases> Times;
	int32 BuildsStillRunning[Cases] = {};
	for (const int32 Count : WorkerCounts)
	{
		FCustomNavRuntimeConfig Config;
		Config.NumQueryWorkers = Count;
		Runtimes.Add(FCustomNavRuntime::Create(Config));
		if (!Runtimes.Last() || !WaitForBuild(*Runtimes.Last(), Region))
		{
			return false;
		}
	}

	FCustomNavRegionBuildRequest Background = Region;
	Background.Region.Key = FCustomNavRegionKey(TEXT("ConcurrentBenchmarkBuild"));
	const TArray<FCustomNavPathSubmission> Paths = MakePaths(Region, true);
	const FModeSamples Paced(TEXT("paced1ms"), PacedPollSeconds, false);
	for (int32 Round = 0; Round < WarmupRounds + MeasuredRounds; ++Round)
	{
		for (int32 Offset = 0; Offset < Cases; ++Offset)
		{
			const int32 CaseIndex = (Round + Offset) % Cases;
			FCustomNavRuntime& Runtime = *Runtimes[CaseIndex];
			FCustomNavSubmitResult Build;
			if (bIsBuilding)
			{
				Build = Runtime.SubmitRegion(Background);
				if (!Test.TestTrue(TEXT("Concurrent benchmark build accepted"), Build.IsAccepted()))
				{
					return false;
				}
			}

			double Milliseconds = 0;
			int64 Polls = 0;
			int64 Inspections = 0;
			if (!RunBurst(Runtime, Paths, Paced, Milliseconds, Polls, Inspections))
			{
				return false;
			}
			if (Round >= WarmupRounds)
			{
				Times[CaseIndex].Add(Milliseconds);
				if (bIsBuilding && !Runtime.GetCurrentMesh(Background.Region.Key).IsValid())
				{
					++BuildsStillRunning[CaseIndex];
				}
			}
			if (bIsBuilding && !WaitForBuildCompletion(Runtime, Build))
			{
				return false;
			}
		}
	}

	for (int32 Index = 0; Index < Cases; ++Index)
	{
		TArray<double>& Samples = Times[Index];
		Samples.Sort();
		const double Median = Samples[Samples.Num() / 2];
		const double Tail = Samples[FMath::CeilToInt(0.95 * Samples.Num()) - 1];
		Test.AddInfo(FString::Printf(
			TEXT(
				"NAVPOOL workers=%d build=%d build_pending_at_end=%d rounds=%d paths=%d p50_ms=%.3f p95_ms=%.3f paths_per_sec=%.1f"),
			WorkerCounts[Index], bIsBuilding ? 1 : 0, BuildsStillRunning[Index], Samples.Num(), Paths.Num(), Median,
			Tail, Paths.Num() * MillisecondsPerSecond / Median));
	}
	return true;
}

bool FCustomNavRuntimePollingExperiment::Run()
{
	constexpr int32 Sides[] = {2, 16};
	for (const int32 Side : Sides)
	{
		const FCustomNavRegionBuildRequest Region = MakeScene(Side);
		// Keep the one-worker baseline comparable with the reported timings.
		FCustomNavRuntimeConfig Config;
		Config.NumQueryWorkers = 1;
		const TUniquePtr<FCustomNavRuntime> Runtime = FCustomNavRuntime::Create(Config);
		if (!Test.TestNotNull(TEXT("Polling experiment runtime created"), Runtime.Get())
			|| !WaitForBuild(*Runtime, Region))
		{
			return false;
		}

		if (!RunCorpus(*Runtime, Region, Side, false) || !RunCorpus(*Runtime, Region, Side, true))
		{
			return false;
		}
	}
	return true;
}

FCustomNavRegionBuildRequest FCustomNavRuntimePollingExperiment::MakeScene(const int32 Side)
{
	using FScene = FCustomNavRuntimeTestScene;
	constexpr double TileSize = FCustomNavTileTestEnv::TileSize;
	constexpr int32 FloorGroup = FCustomNavTileTestEnv::TilesPerAxis;
	FCustomNavRegionBuildRequest Region;
	Region.Region.Key = FCustomNavRegionKey(TEXT("PollingExperiment"));
	Region.Region.Settings = FCustomNavTileTestEnv::MakeSettings(true);
	Region.Region.WorldBounds = FBox(FVector(0, 0, FCustomNavTileTestEnv::RegionMinZ),
		FVector(Side * TileSize, Side * TileSize, FCustomNavTileTestEnv::RegionMaxZ));

	for (int32 Y = 0; Y < Side; Y += FloorGroup)
	{
		for (int32 X = 0; X < Side; X += FloorGroup)
		{
			Region.Geometry.Append(FScene::MakeFloor(FVector((X + 1) * TileSize, (Y + 1) * TileSize, 0)));
		}
	}

	const FVector Offsets[] = {FVector(-280, 220, 0), FVector(220, -260, 0), FVector(270, 270, 0)};
	for (int32 Index = 0; Index < Side * Side; ++Index)
	{
		const FVector TileCenter((Index % Side + 0.5) * TileSize, (Index / Side + 0.5) * TileSize, 0);
		for (const FVector& Offset : Offsets)
		{
			Region.Geometry.Add(FScene::MakeBox(FScene::MakeObstacleBounds(TileCenter + Offset)));
		}
	}
	return Region;
}

TArray<FCustomNavPathSubmission> FCustomNavRuntimePollingExperiment::MakePaths(
	const FCustomNavRegionBuildRequest& Region, const bool bVaried)
{
	constexpr double HalfTile = FCustomNavTileTestEnv::TileSize / 2.0;
	FCustomNavPathSubmission Fixed;
	Fixed.Request.Key = Region.Region.Key;
	Fixed.Request.Start =
		Region.Region.WorldBounds.Min + FVector(HalfTile, HalfTile, -FCustomNavTileTestEnv::RegionMinZ);
	Fixed.Request.Goal = Region.Region.WorldBounds.Max - FVector(HalfTile, HalfTile, FCustomNavTileTestEnv::RegionMaxZ);

	TArray<FCustomNavPathSubmission> Paths;
	Paths.Reserve(BurstSize);
	for (int32 Index = 0; Index < BurstSize; ++Index)
	{
		FCustomNavPathSubmission& Path = Paths.Add_GetRef(Fixed);
		if (bVaried)
		{
			const double X = (Index % EndpointOffsetCount - EndpointOffsetCount / 2) * EndpointOffsetStep;
			const double Y = (Index / EndpointOffsetCount - EndpointOffsetCount / 2) * EndpointOffsetStep;
			Path.Request.Start += FVector(X, Y, 0);
			Path.Request.Goal += FVector(-Y, X, 0);
		}
	}
	return Paths;
}

bool FCustomNavRuntimePollingExperiment::WaitForBuild(
	FCustomNavRuntime& Runtime, const FCustomNavRegionBuildRequest& Region) const
{
	return WaitForBuildCompletion(Runtime, Runtime.SubmitRegion(Region));
}

bool FCustomNavRuntimePollingExperiment::WaitForBuildCompletion(
	FCustomNavRuntime& Runtime, const FCustomNavSubmitResult& Submitted) const
{
	if (!Test.TestTrue(TEXT("Polling experiment build accepted"), Submitted.IsAccepted()))
	{
		Test.AddInfo(Submitted.Diagnostics.ToString());
		return false;
	}

	TArray<FCustomNavRequestHandle> Pending = {Submitted.Handle};
	TArray<FCustomNavBuildCompletion> Completed;
	const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
	while (!Pending.IsEmpty() && FPlatformTime::Seconds() < Deadline)
	{
		Runtime.CollectBuilds(Pending, Completed);
		FPlatformProcess::SleepNoStats(0.0f);
	}
	if (Completed.Num() != 1)
	{
		Test.AddError(TEXT("Polling experiment build did not complete"));
		return false;
	}
	if (Completed[0].Status != ECustomNavBuildStatus::Success || !Completed[0].bIsCurrent)
	{
		Test.AddError(
			FString::Printf(TEXT("Polling experiment build failed: %s"), *Completed[0].Diagnostics.ToString()));
		return false;
	}
	return true;
}

bool FCustomNavRuntimePollingExperiment::RunCorpus(
	FCustomNavRuntime& Runtime, const FCustomNavRegionBuildRequest& Region, const int32 Side, const bool bVaried)
{
	const TArray<FCustomNavPathSubmission> Paths = MakePaths(Region, bVaried);
	FModeSamples Modes[] = {
		{TEXT("eager"), 0.0f, false},
		{TEXT("paced1ms"), PacedPollSeconds, false},
		{TEXT("experimental_tail"), 0.0f, true},
	};
	constexpr int32 ModeCount = UE_ARRAY_COUNT(Modes);

	for (int32 Round = 0; Round < WarmupRounds + MeasuredRounds; ++Round)
	{
		for (int32 Order = 0; Order < ModeCount; ++Order)
		{
			const int32 DirectionalOrder = Round % 2 == 0 ? Order : ModeCount - 1 - Order;
			FModeSamples& Mode = Modes[(Round / 2 + DirectionalOrder) % ModeCount];
			double Milliseconds = 0.0;
			int64 Polls = 0;
			int64 Inspections = 0;
			if (!RunBurst(Runtime, Paths, Mode, Milliseconds, Polls, Inspections))
			{
				return false;
			}
			if (Round >= WarmupRounds)
			{
				Mode.Milliseconds.Add(Milliseconds);
				Mode.Polls += Polls;
				Mode.Inspections += Inspections;
			}
		}
	}

	const TCHAR* Corpus = bVaried ? TEXT("varied1024") : TEXT("fixed");
	for (FModeSamples& Mode : Modes)
	{
		Report(Mode.Milliseconds, Mode.Label, Corpus, Side, Mode.Polls, Mode.Inspections);
	}
	return true;
}

bool FCustomNavRuntimePollingExperiment::RunBurst(FCustomNavRuntime& Runtime,
	const TArray<FCustomNavPathSubmission>& Paths, const FModeSamples& Mode, double& OutMilliseconds, int64& OutPolls,
	int64& OutHandleInspections) const
{
	TArray<FCustomNavRequestHandle> Pending;
	TArray<FCustomNavPathCompletion> Completed;
	Pending.Reserve(Paths.Num());
	Completed.Reserve(Paths.Num());

	const double Start = FPlatformTime::Seconds();
	const double Deadline = Start + TimeoutSeconds;
	for (const FCustomNavPathSubmission& Path : Paths)
	{
		const FCustomNavSubmitResult Submitted = Runtime.SubmitPath(Path);
		if (!Submitted.IsAccepted())
		{
			Test.AddError(TEXT("Polling experiment path refused"));
			return false;
		}
		Pending.Add(Submitted.Handle);
	}

	// With one FIFO worker and no cancellations, the last result becomes ready after all earlier results.
	if (Mode.bIsTailOnly)
	{
		bool bLastFinished = false;
		while (!bLastFinished && FPlatformTime::Seconds() < Deadline)
		{
			++OutPolls;
			++OutHandleInspections;
			bLastFinished = Runtime.IsPathFinishedForTesting(Pending.Last());
			if (!bLastFinished)
			{
				FPlatformProcess::SleepNoStats(0.0f);
			}
		}
		if (!bLastFinished)
		{
			Test.AddError(TEXT("Polling experiment timed out waiting for the last handle"));
			return false;
		}
	}

	while (!Pending.IsEmpty() && FPlatformTime::Seconds() < Deadline)
	{
		++OutPolls;
		OutHandleInspections += Pending.Num();
		Runtime.CollectPaths(Pending, Completed);
		if (!Pending.IsEmpty())
		{
			FPlatformProcess::SleepNoStats(Mode.PollDelaySeconds);
		}
	}

	OutMilliseconds = (FPlatformTime::Seconds() - Start) * MillisecondsPerSecond;
	if (Completed.Num() != Paths.Num())
	{
		Test.AddError(TEXT("Polling experiment did not collect every result"));
		return false;
	}
	for (const FCustomNavPathCompletion& Completion : Completed)
	{
		if (Completion.Result.Status != ECustomNavPathStatus::Complete)
		{
			Test.AddError(FString::Printf(
				TEXT("Polling experiment path status was %d"), static_cast<int32>(Completion.Result.Status)));
			return false;
		}
	}
	return true;
}

void FCustomNavRuntimePollingExperiment::Report(TArray<double>& Samples, const TCHAR* Mode, const TCHAR* Corpus,
	const int32 Side, const int64 Polls, const int64 HandleInspections) const
{
	Samples.Sort();
	const int32 Count = Samples.Num();
	const int32 MedianIndex = (Count - 1) / 2;
	const int32 TailIndex = FMath::CeilToInt(0.95 * Count) - 1;
	Test.AddInfo(FString::Printf(
		TEXT(
			"NAVPOLL side=%d corpus=%s mode=%s bursts=%d paths_per_burst=%d p50_ms=%.6f p95_ms=%.6f mean_calls=%.2f mean_handle_inspections=%.2f"),
		Side, Corpus, Mode, Count, BurstSize, Samples[MedianIndex], Samples[TailIndex],
		static_cast<double>(Polls) / Count, static_cast<double>(HandleInspections) / Count));
}

#endif
