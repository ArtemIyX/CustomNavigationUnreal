// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavRuntimeTestEnv::FCustomNavRuntimeTestEnv(FAutomationTestBase& InTest)
	: Test(InTest)
	, Gate(MakeShared<FCustomNavRuntimeTestGate, ESPMode::ThreadSafe>())
{
}

FCustomNavRuntimeTestEnv::~FCustomNavRuntimeTestEnv()
{
	Gate->ReleaseAll();
}

bool FCustomNavRuntimeTestEnv::Init(const FCustomNavRuntimeConfig& Config)
{
	FCustomNavRuntimeConfig GatedConfig = Config;
	GatedConfig.ProbeForTesting = Gate;
	Runtime = FCustomNavRuntime::Create(GatedConfig);
	return Test.TestTrue(TEXT("Runtime created"), Runtime.IsValid());
}

bool FCustomNavRuntimeTestEnv::InitSerial()
{
	FCustomNavRuntimeConfig Config;
	Config.NumQueryWorkers = 1;
	return Init(Config);
}

FCustomNavRegionMeshPtr FCustomNavRuntimeTestEnv::BuildRegion(const FCustomNavRegionBuildRequest& Request) const
{
	const FString What = Request.Region.Key.ToString();
	const FCustomNavRequestHandle Handle = TestAccepted(What, Runtime->SubmitRegion(Request));
	TestBuild(What, WaitForBuild(What, Handle), ECustomNavBuildStatus::Success, true);
	const FCustomNavRegionMeshPtr Mesh = Runtime->GetCurrentMesh(Request.Region.Key);
	Test.TestTrue(FString::Printf(TEXT("%s: published"), *What), Mesh.IsValid());
	return Mesh;
}

FCustomNavPathResult FCustomNavRuntimeTestEnv::FindPath(
	const FString& What, const FCustomNavPathSubmission& Submission) const
{
	return WaitForPath(What, TestAccepted(What, Runtime->SubmitPath(Submission)));
}

TArray<FCustomNavRequestHandle> FCustomNavRuntimeTestEnv::SubmitPaths(
	const FString& What, const FCustomNavPathSubmission& Submission, const int32 Num) const
{
	TArray<FCustomNavRequestHandle> Handles;
	Handles.Reserve(Num);
	for (int32 Index = 0; Index < Num; ++Index)
	{
		Handles.Add(TestAccepted(What, Runtime->SubmitPath(Submission)));
	}
	return Handles;
}

FCustomNavRequestHandle FCustomNavRuntimeTestEnv::TestAccepted(
	const FString& What, const FCustomNavSubmitResult& Result) const
{
	const FString Diagnostics = Result.Diagnostics.ToString();
	Test.TestEqual(
		FString::Printf(TEXT("%s: accepted %s"), *What, *Diagnostics), Result.Status, ECustomNavSubmitStatus::Accepted);
	Test.TestTrue(FString::Printf(TEXT("%s: has a handle"), *What), Result.Handle.IsValid());
	return Result.Handle;
}

void FCustomNavRuntimeTestEnv::TestRefused(
	const FString& What, const FCustomNavSubmitResult& Result, const ECustomNavSubmitStatus Expected) const
{
	Test.TestEqual(FString::Printf(TEXT("%s: refused"), *What), Result.Status, Expected);
	Test.TestFalse(FString::Printf(TEXT("%s: has no handle"), *What), Result.Handle.IsValid());
}

void FCustomNavRuntimeTestEnv::TestBuild(const FString& What, const FCustomNavBuildCompletion& Completion,
	const ECustomNavBuildStatus Expected, const bool bIsExpectedCurrent) const
{
	const FString Diagnostics = Completion.Diagnostics.ToString();
	Test.TestEqual(FString::Printf(TEXT("%s: build status %s"), *What, *Diagnostics), Completion.Status, Expected);
	Test.TestTrue(FString::Printf(TEXT("%s: has a revision"), *What), Completion.Revision > 0);
	const bool bIsCurrent = Completion.bIsCurrent != 0;
	Test.TestEqual(FString::Printf(TEXT("%s: is current"), *What), bIsCurrent, bIsExpectedCurrent);
}

void FCustomNavRuntimeTestEnv::TestMatchesFreshBuild(
	const FString& What, const FCustomNavRegionBuildRequest& Input) const
{
	const FCustomNavRegionMeshPtr Mesh = Runtime->GetCurrentMesh(Input.Region.Key);
	FCustomNavRegionBuildRequest FreshInput = Input;
	FreshInput.Region.Key = FCustomNavRegionKey(TEXT("FreshBuild"));
	const FCustomNavRegionMeshPtr FreshMesh = BuildRegion(FreshInput);
	if (Test.TestTrue(FString::Printf(TEXT("%s: both meshes exist"), *What), Mesh.IsValid() && FreshMesh.IsValid()))
	{
		Test.TestTrue(FString::Printf(TEXT("%s: vertices match a fresh build"), *What),
			Mesh->PolyVertices == FreshMesh->PolyVertices);
		Test.TestTrue(FString::Printf(TEXT("%s: polygons match a fresh build"), *What),
			Mesh->PolyIndices == FreshMesh->PolyIndices && Mesh->PolyOffsets == FreshMesh->PolyOffsets);
	}
	Runtime->RemoveRegion(FreshInput.Region.Key);
}

void FCustomNavRuntimeTestEnv::TestCancelled(const FString& What, const FCustomNavPathResult& Result) const
{
	Test.TestEqual(FString::Printf(TEXT("%s: cancelled"), *What), Result.Status, ECustomNavPathStatus::Cancelled);
	Test.TestEqual(FString::Printf(TEXT("%s: no waypoints"), *What), Result.Waypoints.Num(), 0);
	Test.TestTrue(FString::Printf(TEXT("%s: no revision"), *What), Result.Revision == 0);
}

void FCustomNavRuntimeTestEnv::TestNothingHeld(const FString& What) const
{
	const FCustomNavRuntimeStats Stats = Runtime->GetStats();
	Test.TestEqual(FString::Printf(TEXT("%s: path requests"), *What), Stats.NumPathRequests, 0);
	Test.TestEqual(FString::Printf(TEXT("%s: build requests"), *What), Stats.NumBuildRequests, 0);
	Test.TestEqual(FString::Printf(TEXT("%s: route bytes"), *What), Stats.PathResultBytes, static_cast<int64>(0));
	Test.TestEqual(FString::Printf(TEXT("%s: geometry bytes"), *What), Stats.GeometryBytes, static_cast<int64>(0));
}

TArray<FCustomNavBuildCompletion> FCustomNavRuntimeTestEnv::WaitForBuilds(
	const FString& What, const TArray<FCustomNavRequestHandle>& Handles) const
{
	TArray<FCustomNavRequestHandle> Pending = Handles;
	TArray<FCustomNavBuildCompletion> Completions;
	Completions.Reserve(Handles.Num());
	const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
	Runtime->CollectBuilds(Pending, Completions);
	while (!Pending.IsEmpty() && WaitForPoll(What, Deadline))
	{
		Runtime->CollectBuilds(Pending, Completions);
	}
	return Completions;
}

TArray<FCustomNavPathCompletion> FCustomNavRuntimeTestEnv::WaitForPaths(
	const FString& What, const TArray<FCustomNavRequestHandle>& Handles) const
{
	TArray<FCustomNavRequestHandle> Pending = Handles;
	TArray<FCustomNavPathCompletion> Completions;
	Completions.Reserve(Handles.Num());
	const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
	Runtime->CollectPaths(Pending, Completions);
	while (!Pending.IsEmpty() && WaitForPoll(What, Deadline))
	{
		Runtime->CollectPaths(Pending, Completions);
	}
	return Completions;
}

FCustomNavBuildCompletion FCustomNavRuntimeTestEnv::WaitForBuild(
	const FString& What, const FCustomNavRequestHandle& Handle) const
{
	const TArray<FCustomNavBuildCompletion> Completions = WaitForBuilds(What, {Handle});
	const bool bHasResult = Test.TestEqual(FString::Printf(TEXT("%s: one result"), *What), Completions.Num(), 1);
	return bHasResult ? Completions[0] : FCustomNavBuildCompletion();
}

FCustomNavPathResult FCustomNavRuntimeTestEnv::WaitForPath(
	const FString& What, const FCustomNavRequestHandle& Handle) const
{
	const TArray<FCustomNavPathCompletion> Completions = WaitForPaths(What, {Handle});
	const bool bHasResult = Test.TestEqual(FString::Printf(TEXT("%s: one result"), *What), Completions.Num(), 1);
	return bHasResult ? Completions[0].Result : FCustomNavPathResult();
}

bool FCustomNavRuntimeTestEnv::WaitForPoll(const FString& What, const double Deadline) const
{
	if (FPlatformTime::Seconds() > Deadline)
	{
		Test.AddError(FString::Printf(TEXT("%s: timed out"), *What));
		return false;
	}
	FPlatformProcess::Sleep(PollSeconds);
	return true;
}

#endif
