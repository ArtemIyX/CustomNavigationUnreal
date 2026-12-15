#include "Tests/CustomNavigationRuntimeBenchmark.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Data/Struct/CustomNavigationBuildCompletion.h"
#include "Data/Struct/CustomNavigationPathCompletion.h"
#include "Data/Struct/CustomNavigationRuntimeConfig.h"
#include "Runtime/CustomNavigationRuntime.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeBenchmarkTest, "NavigationBenchmarks.Runtime", FCustomNavTileTestEnv::Flags)

bool FCustomNavRuntimeBenchmarkTest::RunTest(const FString& Parameters)
{
	FCustomNavRuntimeBenchmark Benchmark(*this);
	return Benchmark.Run();
}

FCustomNavRuntimeBenchmark::FCustomNavRuntimeBenchmark(FAutomationTestBase& InTest)
	: Test(InTest)
{
}

bool FCustomNavRuntimeBenchmark::Run()
{
	Test.AddInfo(
		FString::Printf(TEXT("NAVBENCH host=%s cores=%d logical=%d warmup=%d burst=%d"), *FPlatformMisc::GetCPUBrand(),
			FPlatformMisc::NumberOfCores(), FPlatformMisc::NumberOfCoresIncludingHyperthreads(), Warmup, BurstSize));
	constexpr int32 Sides[] = {2, 8, 16};
	for (const int32 Side : Sides)
	{
		if (!RunScene(Side))
		{
			return false;
		}
	}
	return true;
}

bool FCustomNavRuntimeBenchmark::RunScene(const int32 Side)
{
	Samples.Reset();
	const FCustomNavRegionBuildRequest Region = MakeScene(Side);
	// Keep the one-worker baseline comparable with the reported timings.
	FCustomNavRuntimeConfig Config;
	Config.NumQueryWorkers = 1;
	const TUniquePtr<FCustomNavRuntime> Runtime = FCustomNavRuntime::Create(Config);
	if (!Test.TestNotNull(TEXT("Navigation runtime created"), Runtime.Get()) || !RunBuilds(*Runtime, Region))
	{
		return false;
	}
	const FCustomNavRegionMeshPtr Mesh = Runtime->GetCurrentMesh(Region.Region.Key);
	if (!Test.TestTrue(TEXT("All benchmark tiles published"), Mesh.IsValid() && Mesh->Tiles.Num() == Side * Side))
	{
		return false;
	}
	int32 NumPolys = 0;
	int32 NumDetourBytes = 0;
	for (const FCustomNavTileInfo& Tile : Mesh->Tiles)
	{
		NumPolys += Tile.NumPolygons;
		NumDetourBytes += Tile.DataSize;
	}
	Test.AddInfo(FString::Printf(TEXT("NAVBENCH scene=%dx%d chunks=%d polys=%d detour_bytes=%d"), Side, Side,
		Region.Geometry.Num(), NumPolys, NumDetourBytes));

	const double HalfTile = FCustomNavTileTestEnv::TileSize / 2.0;
	const FVector Inset(HalfTile, HalfTile, -FCustomNavTileTestEnv::RegionMinZ);
	FCustomNavPathSubmission Path;
	Path.Request.Key = Region.Region.Key;
	Path.Request.Start = Region.Region.WorldBounds.Min + Inset;
	Path.Request.Goal = Region.Region.WorldBounds.Max - FVector(HalfTile, HalfTile, FCustomNavTileTestEnv::RegionMaxZ);
	if (!RunPaths(*Runtime, Path, false) || !RunPaths(*Runtime, Path, true))
	{
		return false;
	}
	Report(Side);
	return true;
}

FCustomNavRegionBuildRequest FCustomNavRuntimeBenchmark::MakeScene(const int32 Side)
{
	using FScene = FCustomNavRuntimeTestScene;
	constexpr double TileSize = FCustomNavTileTestEnv::TileSize;
	FCustomNavRegionBuildRequest Region;
	Region.Region.Key = FCustomNavRegionKey(TEXT("Benchmark"));
	Region.Region.Settings = FCustomNavTileTestEnv::MakeSettings(true);
	Region.Region.WorldBounds = FBox(FVector(0, 0, FCustomNavTileTestEnv::RegionMinZ),
		FVector(Side * TileSize, Side * TileSize, FCustomNavTileTestEnv::RegionMaxZ));

	constexpr int32 FloorGroup = FCustomNavTileTestEnv::TilesPerAxis;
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

bool FCustomNavRuntimeBenchmark::RunBuilds(FCustomNavRuntime& Runtime, const FCustomNavRegionBuildRequest& Region)
{
	const int32 Side = FMath::RoundToInt(Region.Region.WorldBounds.GetSize().X / FCustomNavTileTestEnv::TileSize);
	for (int32 Index = 0; Index < Warmup + BuildSamples; ++Index)
	{
		const double Start = FPlatformTime::Seconds();
		const FCustomNavSubmitResult Submission = Runtime.SubmitRegion(Region);
		if (!RecordBuild(Runtime, Submission, Start, Side * Side, false, Index >= Warmup))
		{
			return false;
		}
	}
	const double HalfTile = FCustomNavTileTestEnv::TileSize / 2.0;
	const FBox Changed = FCustomNavRuntimeTestScene::MakeObstacleBounds(FVector(HalfTile, HalfTile, 0));
	FCustomNavRegionUpdateRequest WithoutObstacle =
		FCustomNavRuntimeTestScene::MakeUpdate(Region.Region.Key, Region.Geometry, Changed);
	FCustomNavRegionUpdateRequest WithObstacle = WithoutObstacle;
	WithObstacle.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(Changed));
	for (int32 Index = 0; Index < Warmup + BuildSamples; ++Index)
	{
		FCustomNavRegionUpdateRequest& Edit = Index % 2 == 0 ? WithObstacle : WithoutObstacle;
		Edit.ExpectedRevision = Runtime.GetCurrentMesh(Region.Region.Key)->Revision;
		const double Start = FPlatformTime::Seconds();
		const FCustomNavSubmitResult Submission = Runtime.SubmitUpdate(Edit);
		if (!RecordBuild(Runtime, Submission, Start, 1, true, Index >= Warmup))
		{
			return false;
		}
	}
	return true;
}

bool FCustomNavRuntimeBenchmark::RecordBuild(FCustomNavRuntime& Runtime, const FCustomNavSubmitResult& Submission,
	const double Start, const int32 RebuiltTiles, const bool bIsEdit, const bool bRecord)
{
	const double Admitted = FPlatformTime::Seconds();
	if (!Test.TestTrue(TEXT("Benchmark build accepted"), Submission.IsAccepted()))
	{
		Test.AddInfo(Submission.Diagnostics.ToString());
		return false;
	}
	TArray<FCustomNavRequestHandle> Pending = {Submission.Handle};
	TArray<FCustomNavBuildCompletion> Results;
	double Completed = Admitted;
	do
	{
		Runtime.CollectBuilds(Pending, Results);
		Completed = FPlatformTime::Seconds();
		if (!Results.IsEmpty())
		{
			break;
		}
		FPlatformProcess::SleepNoStats(0.0f);
	}
	while (Completed - Start < TimeoutSeconds);

	if (!Test.TestTrue(TEXT("Benchmark build completed"),
			Results.Num() == 1 && Results[0].Status == ECustomNavBuildStatus::Success && Results[0].bIsCurrent))
	{
		if (!Results.IsEmpty())
		{
			Test.AddInfo(Results[0].Diagnostics.ToString());
		}
		return false;
	}
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Results[0].Key);
	if (!Test.TestTrue(
			TEXT("Benchmark rebuilt expected tiles"), Mesh.IsValid() && Mesh->NumRebuiltTiles() == RebuiltTiles))
	{
		return false;
	}
	if (bRecord)
	{
		double BakeMs = 0.0;
		double SnapshotMs = 0.0;
		for (const FCustomNavTileInfo& Tile : Mesh->Tiles)
		{
			if (Tile.bRebuilt)
			{
				BakeMs += Tile.BakeMs;
				SnapshotMs += Tile.CollectMs;
			}
		}
		AddMetric(bIsEdit ? TEXT("edit_wall") : TEXT("build_wall"), Milliseconds(Start, Completed));
		AddMetric(bIsEdit ? TEXT("edit_admit") : TEXT("build_admit"), Milliseconds(Start, Admitted));
		AddMetric(bIsEdit ? TEXT("edit_snapshot") : TEXT("build_snapshot"), SnapshotMs);
		AddMetric(bIsEdit ? TEXT("edit_bake") : TEXT("build_bake"), BakeMs);
		AddMetric(bIsEdit ? TEXT("edit_assembly") : TEXT("build_assembly"),
			Mesh->StageTimingsMs.FindRef(TEXT("TileAssembly")));
	}
	return true;
}

bool FCustomNavRuntimeBenchmark::RunPaths(
	FCustomNavRuntime& Runtime, const FCustomNavPathSubmission& Path, const bool bIsBurst)
{
	const int32 Repeats = bIsBurst ? BurstSamples : SingleSamples;
	const int32 NumPaths = bIsBurst ? BurstSize : 1;
	for (int32 Index = 0; Index < Warmup + Repeats; ++Index)
	{
		FCustomNavPathSubmission Query = Path;
		if (Index % 2 != 0)
		{
			Swap(Query.Request.Start, Query.Request.Goal);
		}
		if (!MeasurePaths(Runtime, Query, NumPaths, Index >= Warmup))
		{
			return false;
		}
	}
	return true;
}

bool FCustomNavRuntimeBenchmark::MeasurePaths(
	FCustomNavRuntime& Runtime, const FCustomNavPathSubmission& Path, const int32 NumPaths, const bool bRecord)
{
	TArray<FCustomNavRequestHandle> Pending;
	TArray<FCustomNavPathCompletion> Ready;
	TMap<uint64, double> StartById;
	Pending.Reserve(NumPaths);
	Ready.Reserve(NumPaths);
	StartById.Reserve(NumPaths);
	const bool bIsBurst = NumPaths > 1;
	const double BatchStart = FPlatformTime::Seconds();
	double AdmitMs = 0.0;
	for (int32 Index = 0; Index < NumPaths; ++Index)
	{
		const double Start = FPlatformTime::Seconds();
		const FCustomNavSubmitResult Result = Runtime.SubmitPath(Path);
		AdmitMs += Milliseconds(Start, FPlatformTime::Seconds());
		if (!Result.IsAccepted())
		{
			Test.AddError(
				FString::Printf(TEXT("Benchmark path refused with status %d"), static_cast<int32>(Result.Status)));
			return false;
		}
		Pending.Add(Result.Handle);
		StartById.Add(Result.Handle.Id, Start);
	}

	double Observed = BatchStart;
	double ReadyCollectMs = 0.0;
	int32 Completed = 0;
	while (!Pending.IsEmpty() && Observed - BatchStart < TimeoutSeconds)
	{
		Ready.Reset();
		const double BeforeCollect = FPlatformTime::Seconds();
		Runtime.CollectPaths(Pending, Ready);
		Observed = FPlatformTime::Seconds();
		if (Ready.IsEmpty())
		{
			FPlatformProcess::SleepNoStats(0.0f);
			continue;
		}
		ReadyCollectMs += Milliseconds(BeforeCollect, Observed);
		for (const FCustomNavPathCompletion& Completion : Ready)
		{
			if (Completion.Result.Status != ECustomNavPathStatus::Complete)
			{
				Test.AddError(FString::Printf(
					TEXT("Benchmark route did not complete, status %d"), static_cast<int32>(Completion.Result.Status)));
				return false;
			}
			if (bRecord)
			{
				AddMetric(bIsBurst ? TEXT("burst_path_wall") : TEXT("path_wall"),
					Milliseconds(StartById.FindChecked(Completion.Handle.Id), Observed));
			}
			++Completed;
		}
	}
	if (!Test.TestEqual(TEXT("Every benchmark path completed"), Completed, NumPaths))
	{
		return false;
	}
	if (bRecord)
	{
		AddMetric(bIsBurst ? TEXT("burst_admit_total") : TEXT("path_admit"), AdmitMs);
		AddMetric(bIsBurst ? TEXT("burst_collect_ready_total") : TEXT("path_collect_ready"), ReadyCollectMs);
		if (bIsBurst)
		{
			AddMetric(TEXT("burst_wall"), Milliseconds(BatchStart, Observed));
		}
	}
	return true;
}

double FCustomNavRuntimeBenchmark::Milliseconds(const double Start, const double End)
{
	return (End - Start) * 1000.0;
}

double FCustomNavRuntimeBenchmark::Percentile(const TArray<double>& Sorted, const double Fraction)
{
	return Sorted[FMath::Clamp(FMath::CeilToInt(Fraction * Sorted.Num()) - 1, 0, Sorted.Num() - 1)];
}

void FCustomNavRuntimeBenchmark::AddMetric(const FName Metric, const double Sample)
{
	Samples.FindOrAdd(Metric).Add(Sample);
}

void FCustomNavRuntimeBenchmark::Report(const int32 Side)
{
	Samples.KeySort(FNameLexicalLess());
	for (TPair<FName, TArray<double>>& Series : Samples)
	{
		Series.Value.Sort();
		Test.AddInfo(
			FString::Printf(TEXT("NAVBENCH scene=%dx%d metric=%s n=%d p50_ms=%.6f p95_ms=%.6f p99_ms=%.6f max_ms=%.6f"),
				Side, Side, *Series.Key.ToString(), Series.Value.Num(), Percentile(Series.Value, 0.50),
				Percentile(Series.Value, 0.95), Percentile(Series.Value, 0.99), Series.Value.Last()));
	}
}

#endif
