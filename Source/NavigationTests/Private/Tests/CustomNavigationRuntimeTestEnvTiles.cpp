// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "HAL/PlatformTime.h"

#if WITH_DEV_AUTOMATION_TESTS

bool FCustomNavRuntimeTestEnv::SetUpStreaming(const FCustomNavRegionBuildRequest& Request) const
{
	const FString What = Request.Region.Key.ToString();
	const FCustomNavRequestHandle Handle = TestAccepted(What, Runtime->SubmitRegion(Request));
	const FCustomNavBuildCompletion Completion = WaitForBuild(What, Handle);
	TestBuild(What, Completion, ECustomNavBuildStatus::NoGeometry, true);
	const bool bHasNoMesh = Test.TestFalse(FString::Printf(TEXT("%s: has no mesh before a tile is loaded"), *What),
		Runtime->GetCurrentMesh(Request.Region.Key).IsValid());
	return bHasNoMesh && Completion.Status == ECustomNavBuildStatus::NoGeometry;
}

uint64 FCustomNavRuntimeTestEnv::LoadTile(const FCustomNavTileLoadRequest& Request) const
{
	const FString What = Request.Key.ToString();
	const FCustomNavSubmitResult Result = Runtime->SubmitTileLoad(Request);
	const FCustomNavTileCompletion Completion = WaitForTile(What, TestAccepted(What, Result));
	TestTile(What, Completion, ECustomNavBuildStatus::Success);
	Test.TestEqual(
		FString::Printf(TEXT("%s: completed for its generation"), *What), Completion.Generation, Result.Generation);
	return Completion.Status == ECustomNavBuildStatus::Success ? Result.Generation : 0;
}

FCustomNavTileCompletion FCustomNavRuntimeTestEnv::UnloadTile(const FCustomNavTileUnloadRequest& Request) const
{
	const FString What = Request.Key.ToString();
	return WaitForTile(What, TestAccepted(What, Runtime->SubmitTileUnload(Request)));
}

void FCustomNavRuntimeTestEnv::TestTile(
	const FString& What, const FCustomNavTileCompletion& Completion, const ECustomNavBuildStatus Expected) const
{
	const FString Diagnostics = Completion.Diagnostics.ToString();
	Test.TestEqual(FString::Printf(TEXT("%s: tile status %s"), *What, *Diagnostics), Completion.Status, Expected);
	const bool bIsPublication = Expected == ECustomNavBuildStatus::Success
							 || Expected == ECustomNavBuildStatus::NoGeometry
							 || Expected == ECustomNavBuildStatus::NoWalkableSurface;
	const bool bHasRevision = Completion.Revision > 0;
	Test.TestEqual(FString::Printf(TEXT("%s: has a revision"), *What), bHasRevision, bIsPublication);
}

TArray<FCustomNavTileCompletion> FCustomNavRuntimeTestEnv::WaitForTiles(
	const FString& What, const TArray<FCustomNavRequestHandle>& Handles) const
{
	TArray<FCustomNavRequestHandle> Pending = Handles;
	TArray<FCustomNavTileCompletion> Completions;
	Completions.Reserve(Handles.Num());
	const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
	Runtime->CollectTiles(Pending, Completions);
	while (!Pending.IsEmpty() && WaitForPoll(What, Deadline))
	{
		Runtime->CollectTiles(Pending, Completions);
	}
	return Completions;
}

FCustomNavTileCompletion FCustomNavRuntimeTestEnv::WaitForTile(
	const FString& What, const FCustomNavRequestHandle& Handle) const
{
	const TArray<FCustomNavTileCompletion> Completions = WaitForTiles(What, {Handle});
	const bool bHasResult = Test.TestEqual(FString::Printf(TEXT("%s: one result"), *What), Completions.Num(), 1);
	return bHasResult ? Completions[0] : FCustomNavTileCompletion();
}

bool FCustomNavRuntimeTestEnv::WaitForGeometryRelease(const FString& What) const
{
	const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
	while (Runtime->GetStats().GeometryBytes > 0)
	{
		if (!WaitForPoll(What, Deadline))
		{
			return false;
		}
	}
	return true;
}

#endif
