// Created by Stalker7274

#include "Tests/CustomNavigationPathTestEnv.h"
#include "Tests/CustomNavigationPathTestLauncher.h"
#include "Tests/CustomNavigationPathTestQueue.h"
#include "Navigation/CustomNavigationHardcodedProvider.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Navigation/Debug/CustomNavigationDebugActor.h"
#include "Engine/World.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavPathTestEnv::FCustomNavPathTestEnv(FAutomationTestBase& InTest)
	: Test(InTest)
	, Queue(MakeShared<FCustomNavPathTestQueue>())
	, Provider(MakeShared<FCustomNavHardcodedGeometryProvider>(TEXT("PathTests")))
{
}

FCustomNavPathTestEnv::~FCustomNavPathTestEnv() = default;

bool FCustomNavPathTestEnv::Init()
{
	if (!World.CreateTestWorld(EWorldType::Game))
	{
		World.ForwardErrorMessages(&Test);
		return false;
	}
	Subsystem = UCustomNavigationWorldSubsystem::Get(World.GetTestWorld());
	if (!Test.TestNotNull(TEXT("Subsystem exists in a game world"), Subsystem))
	{
		return false;
	}
	ConfigureManualBuilds();
	ProviderHandle = Subsystem->RegisterGeometryProvider(Provider);
	return Test.TestTrue(TEXT("Provider registered"), ProviderHandle.IsValid());
}

void FCustomNavPathTestEnv::ConfigureManualBuilds() const
{
	const TSharedRef<FCustomNavBuildExecutor, ESPMode::ThreadSafe> Executor =
		MakeShared<FCustomNavBuildExecutor, ESPMode::ThreadSafe>();
	Executor->LaunchWorker = FCustomNavPathTestLauncher{Queue};
	Subsystem->SetAutoScheduleForTesting(false);
	Subsystem->SetBuildExecutorForTesting(Executor);
	// No debounce and a frozen clock: a dirty region is due at once and never starves, so obsolete jobs are dropped.
	Subsystem->SetClockForTesting(&FCustomNavPathTestEnv::GetFrozenTime);
	FCustomNavSchedulingPolicy Policy;
	Policy.DebounceSeconds = 0.0;
	Subsystem->SetSchedulingPolicy(Policy);
}

UCustomNavigationWorldSubsystem& FCustomNavPathTestEnv::GetSubsystem() const
{
	check(Subsystem);
	return *Subsystem;
}

FCustomNavHardcodedGeometryProvider& FCustomNavPathTestEnv::GetProvider() const
{
	return *Provider;
}

UWorld* FCustomNavPathTestEnv::GetWorld() const
{
	return World.GetTestWorld();
}

void FCustomNavPathTestEnv::AddDefaultScene(const FVector& Center) const
{
	Provider->AddDefaultTestScene(Center, SceneHalfSize);
}

FBox FCustomNavPathTestEnv::GetDefaultSceneBlocker(const FVector& Center, const double HalfSize)
{
	const FVector Min(BlockerMinX * HalfSize, BlockerMinY * HalfSize, RegionMinZ);
	const FVector Max(BlockerMaxX * HalfSize, BlockerMaxY * HalfSize, BlockerHeight);
	return FBox(Center + Min, Center + Max);
}

FVector FCustomNavPathTestEnv::GetDefaultSceneStart(const FVector& Center)
{
	return Center + FVector(RouteX * SceneHalfSize, RouteStartY * SceneHalfSize, 0.0);
}

FVector FCustomNavPathTestEnv::GetDefaultSceneGoal(const FVector& Center)
{
	return Center + FVector(RouteX * SceneHalfSize, RouteGoalY * SceneHalfSize, 0.0);
}

bool FCustomNavPathTestEnv::BuildRegion(
	const FCustomNavRegionKey& Key, const FVector& Center, const FCustomNavBuildSettings& Settings) const
{
	FCustomNavRegionRequest Request;
	Request.Key = Key;
	Request.WorldBounds = MakeRegionBounds(Center);
	Request.Settings = Settings;
	const uint64 Revision = Subsystem->RequestRegionBuild(Request);
	if (!Test.TestTrue(FString::Printf(TEXT("%s: request accepted"), *Key.ToString()), Revision > 0))
	{
		return false;
	}
	BuildUntilIdle();
	return Test.TestTrue(
		FString::Printf(TEXT("%s: published"), *Key.ToString()), Subsystem->GetPublishedRegion(Key).IsValid());
}

void FCustomNavPathTestEnv::BuildUntilIdle() const
{
	for (int32 Pass = 0; Pass < MaxSchedulerPasses && HasBuildWork(); ++Pass)
	{
		Subsystem->FlushPendingBuilds();
		RunJobs();
	}
}

void FCustomNavPathTestEnv::RunJobs() const
{
	Queue->RunWorkers();
	Subsystem->ProcessCompletedBuilds();
}

ACustomNavigationDebugActor* FCustomNavPathTestEnv::SpawnDebugActor() const
{
	ACustomNavigationDebugActor* Actor = GetWorld()->SpawnActorDeferred<ACustomNavigationDebugActor>(
		ACustomNavigationDebugActor::StaticClass(), FTransform::Identity);
	if (!Test.TestNotNull(TEXT("Debug actor spawns"), Actor))
	{
		return nullptr;
	}
	Actor->bAutoDetectBoxChanges = false;
	Actor->bBuildOnBeginPlay = false;
	Actor->bAutoRebuildInEditor = false;
	Actor->FinishSpawning(FTransform::Identity);
	return Actor;
}

void FCustomNavPathTestEnv::BuildDebugActor(ACustomNavigationDebugActor& Actor) const
{
	Actor.BuildNavigation();
	BuildUntilIdle();
}

bool FCustomNavPathTestEnv::HasBuildWork() const
{
	return Subsystem->NumPendingRegions() > 0 || Subsystem->IsBuildRunning() || Queue->Workers.Num() > 0;
}

FBox FCustomNavPathTestEnv::MakeRegionBounds(const FVector& Center)
{
	const FVector Min(-RegionHalfSize, -RegionHalfSize, RegionMinZ);
	const FVector Max(RegionHalfSize, RegionHalfSize, RegionMaxZ);
	return FBox(Center + Min, Center + Max);
}

FCustomNavPathRequest FCustomNavPathTestEnv::MakePathRequest(
	const FCustomNavRegionKey& Key, const FVector& Start, const FVector& Goal)
{
	FCustomNavPathRequest Request;
	Request.Key = Key;
	Request.Start = Start;
	Request.Goal = Goal;
	return Request;
}

double FCustomNavPathTestEnv::GetFrozenTime()
{
	return 0.0;
}

#endif
