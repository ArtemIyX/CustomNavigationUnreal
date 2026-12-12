// Created by Stalker7274

#include "Tests/CustomNavigationTileBaseline.h"
#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationPathTestEnv.h"
#include "Tests/CustomNavigationTileBaselineSample.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Navigation/CustomNavigationHardcodedProvider.h"
#include "Navigation/CustomNavigationPathResult.h"
#include "Navigation/CustomNavigationTileInfo.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavTileBaseline::FCustomNavTileBaseline(
	FAutomationTestBase& InTest, const FCustomNavTileTestEnv& InEnv, const FVector& InCenter)
	: Test(InTest)
	, Env(InEnv)
	, Center(InCenter)
{
}

FCustomNavTileBaselineSample FCustomNavTileBaseline::Measure(const FCustomNavRegionKey& Key, const bool bTiled) const
{
	FCustomNavTileBaselineSample Sample;
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	Env.GetProvider().Clear();
	Env.GetProvider().AddDefaultTestScene(Center, FCustomNavPathTestEnv::SceneHalfSize);
	const uint64 Revision = Env.RequestRegion(Key, Center, bTiled);
	if (!Test.TestTrue(FString::Printf(TEXT("%s: request accepted"), *Key.ToString()), Revision > 0))
	{
		return Sample;
	}
	Sample.Build = Env.BuildUntilIdle();
	const FBox Edit = Env.AddObstacle(Center + FVector(EditOffset, EditOffset, 0.0), FVector2D(EditHalfSize));
	Subsystem.InvalidateGeometry(Edit);
	Sample.Edit = Env.BuildUntilIdle();
	Sample.Mesh = Subsystem.GetPublishedRegion(Key);
	Test.TestTrue(FString::Printf(TEXT("%s: edit published"), *Key.ToString()), Sample.Mesh.IsValid());
	Sample.RouteLength = MeasureRoute(Key);
	Sample.TileCacheBytes = Subsystem.GetRegionStatus(Key).TileCacheBytes;
	// The other mode builds next on the same geometry; this region must not pick up its edits.
	Subsystem.RemoveRegion(Key);
	return Sample;
}

void FCustomNavTileBaseline::Report(const FString& Name, const FCustomNavTileBaselineSample& Sample) const
{
	Test.AddInfo(FString::Printf(
		TEXT(
			"%s: full build %d jobs, game thread %.2f ms, bake and publish %.2f ms; edit %d jobs, game thread %.2f ms, "
			"bake and publish %.2f ms"),
		*Name, Sample.Build.Jobs, Sample.Build.FlushMs, Sample.Build.RunMs, Sample.Edit.Jobs, Sample.Edit.FlushMs,
		Sample.Edit.RunMs));
	if (!Sample.Mesh.IsValid())
	{
		return;
	}
	const FCustomNavRegionMesh& Mesh = *Sample.Mesh;
	Test.AddInfo(FString::Printf(TEXT("%s: %d polygons, walkable area %.0f cm^2, route %.0f cm, mesh %llu bytes, "
									  "tile cache %lld bytes"),
		*Name, Mesh.NumPolygons(), Mesh.ComputeProjectedArea(), Sample.RouteLength,
		static_cast<uint64>(Mesh.GetAllocatedSize()), Sample.TileCacheBytes));
	Test.AddInfo(FString::Printf(TEXT("%s: edit stages [ms] %s"), *Name, *FormatStages(Mesh)));
	if (Mesh.Tiles.Num() > 0)
	{
		Test.AddInfo(FString::Printf(TEXT("%s: edit rebuilt %s"), *Name, *FormatRebuiltTiles(Mesh)));
	}
}

double FCustomNavTileBaseline::MeasureRoute(const FCustomNavRegionKey& Key) const
{
	const FCustomNavPathRequest Request = FCustomNavPathTestEnv::MakePathRequest(
		Key, FCustomNavPathTestEnv::GetDefaultSceneStart(Center), FCustomNavPathTestEnv::GetDefaultSceneGoal(Center));
	const FCustomNavPathResult Result = Env.GetSubsystem().FindPath(Request);
	FCustomNavPathTestChecks::TestCompleteRoute(Test, Key.ToString(), Result, Request);
	return ComputeLength(Result.Waypoints);
}

double FCustomNavTileBaseline::ComputeLength(const TArray<FVector>& Waypoints)
{
	double Length = 0.0;
	for (int32 Index = 1; Index < Waypoints.Num(); ++Index)
	{
		Length += FVector::Dist(Waypoints[Index - 1], Waypoints[Index]);
	}
	return Length;
}

FString FCustomNavTileBaseline::FormatStages(const FCustomNavRegionMesh& Mesh)
{
	TArray<FString> Parts;
	Parts.Reserve(Mesh.StageTimingsMs.Num());
	for (const TPair<FName, double>& Stage : Mesh.StageTimingsMs)
	{
		Parts.Add(FString::Printf(TEXT("%s %.2f"), *Stage.Key.ToString(), Stage.Value));
	}
	return FString::Join(Parts, TEXT(", "));
}

FString FCustomNavTileBaseline::FormatRebuiltTiles(const FCustomNavRegionMesh& Mesh)
{
	TArray<FString> Parts;
	Parts.Reserve(Mesh.Tiles.Num());
	for (const FCustomNavTileInfo& Info : Mesh.Tiles)
	{
		if (!Info.bRebuilt)
		{
			continue;
		}
		Parts.Add(FString::Printf(TEXT("tile %s: %d triangles, collect %.2f ms, bake %.2f ms, %d polygons, %d bytes"),
			*Info.Coord.ToString(), Info.NumInputTriangles, Info.CollectMs, Info.BakeMs, Info.NumPolygons,
			Info.DataSize));
	}
	return FString::Join(Parts, TEXT("; "));
}

#endif
