// Created by Stalker7274

#include "Tests/CustomNavigationRuntimePathClient.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HAL/RunnableThread.h"
#include "Misc/AutomationTest.h"
#include "Runtime/CustomNavigationRuntime.h"
#include "Tests/CustomNavigationRuntimeBurst.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavRuntimePathClient::FCustomNavRuntimePathClient(
	FCustomNavRuntime& InRuntime, const FCustomNavPathSubmission& InSubmission)
	: Runtime(InRuntime)
	, Submission(InSubmission)
{
	Accepted.Reserve(NumQueries);
	Pending.Reserve(MaxPending);
	Completions.Reserve(NumQueries);
}

FCustomNavRuntimePathClient::~FCustomNavRuntimePathClient()
{
	Join();
}

bool FCustomNavRuntimePathClient::Start()
{
	Thread.Reset(FRunnableThread::Create(this, TEXT("CustomNavRuntimePathClient")));
	return Thread.IsValid();
}

void FCustomNavRuntimePathClient::Join()
{
	if (Thread.IsValid())
	{
		Thread->WaitForCompletion();
		Thread.Reset();
	}
}

void FCustomNavRuntimePathClient::TestResults(FAutomationTestBase& Test, const FString& What) const
{
	Test.TestEqual(FString::Printf(TEXT("%s: accepted queries"), *What), Accepted.Num(), NumQueries);
	FCustomNavRuntimeBurst::TestOneResultEach(Test, What, Accepted, Completions);
	Test.TestEqual(FString::Printf(TEXT("%s: routes of a replaced revision"), *What), NumOutdatedRoutes, 0);
}

int32 FCustomNavRuntimePathClient::GetNumRoutes() const
{
	int32 NumRoutes = 0;
	for (const FCustomNavPathCompletion& Completion : Completions)
	{
		NumRoutes += Completion.Result.Status == ECustomNavPathStatus::Complete ? 1 : 0;
	}
	return NumRoutes;
}

uint32 FCustomNavRuntimePathClient::Run()
{
	const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
	while (Completions.Num() < NumQueries && FPlatformTime::Seconds() < Deadline)
	{
		Submit();
		Collect();
		FPlatformProcess::YieldThread();
	}
	return 0;
}

void FCustomNavRuntimePathClient::Submit()
{
	while (Accepted.Num() < NumQueries && Pending.Num() < MaxPending)
	{
		const FCustomNavSubmitResult Result = Runtime.SubmitPath(Submission);
		if (Result.Status != ECustomNavSubmitStatus::Accepted)
		{
			return;
		}
		Accepted.Add(Result.Handle);
		Pending.Add(Result.Handle);
	}
}

void FCustomNavRuntimePathClient::Collect()
{
	// The mesh is read first: a route handed out later must not be older than it.
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Submission.Request.Key);
	const uint64 OldestRevision = Mesh.IsValid() ? Mesh->Revision : 0;
	const int32 FirstNew = Completions.Num();
	Runtime.CollectPaths(Pending, Completions);
	for (int32 Index = FirstNew; Index < Completions.Num(); ++Index)
	{
		const FCustomNavPathResult& Result = Completions[Index].Result;
		const bool bIsOutdated = Result.Status == ECustomNavPathStatus::Complete && Result.Revision < OldestRevision;
		NumOutdatedRoutes += bIsOutdated ? 1 : 0;
	}
}

#endif
