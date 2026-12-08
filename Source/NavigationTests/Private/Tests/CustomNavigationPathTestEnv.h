// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Navigation/CustomNavigationGeometryProvider.h"
#include "Navigation/CustomNavigationPathRequest.h"

#if WITH_DEV_AUTOMATION_TESTS

class ACustomNavigationDebugActor;
class FCustomNavHardcodedGeometryProvider;
class UCustomNavigationWorldSubsystem;
struct FCustomNavPathTestQueue;

/**
 * Test world for path queries: the navigation subsystem builds only when the test runs the queued jobs, its clock is
 * frozen and one hardcoded geometry provider is registered.
 */
class FCustomNavPathTestEnv
{
public:
	static constexpr EAutomationTestFlags Flags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	/** Floor half size of AddDefaultScene [cm]. */
	static constexpr double SceneHalfSize = 1000.0;
	/** Half size of every test region; slightly larger than the default scene so its floor edge is inside [cm]. */
	static constexpr double RegionHalfSize = 1100.0;
	static constexpr double RegionMinZ = -100.0;
	static constexpr double RegionMaxZ = 600.0;
	/** Safety limit for BuildUntilIdle; every pass builds one region. */
	static constexpr int32 MaxSchedulerPasses = 8;

	explicit FCustomNavPathTestEnv(FAutomationTestBase& InTest);
	~FCustomNavPathTestEnv();

	FCustomNavPathTestEnv(const FCustomNavPathTestEnv&) = delete;
	FCustomNavPathTestEnv& operator=(const FCustomNavPathTestEnv&) = delete;

	[[nodiscard]] bool Init();

	[[nodiscard]] UCustomNavigationWorldSubsystem& GetSubsystem() const;
	[[nodiscard]] FCustomNavHardcodedGeometryProvider& GetProvider() const;
	[[nodiscard]] UWorld* GetWorld() const;

	/** Adds the provider's default test scene (floor, three tall blocks, one low platform) centred on Center. */
	void AddDefaultScene(const FVector& Center) const;
	/**
	 * First tall block of a default scene with the given floor half size, extended below the floor so routes at floor
	 * height are tested too.
	 */
	[[nodiscard]] static FBox GetDefaultSceneBlocker(const FVector& Center, double HalfSize = SceneHalfSize);
	/** Floor point in front of the blocker; the straight line to GetDefaultSceneGoal crosses it. */
	[[nodiscard]] static FVector GetDefaultSceneStart(const FVector& Center);
	[[nodiscard]] static FVector GetDefaultSceneGoal(const FVector& Center);

	/** Requests a region around Center and builds until it is published. Reports failures to the test. */
	[[nodiscard]] bool BuildRegion(
		const FCustomNavRegionKey& Key, const FVector& Center, const FCustomNavBuildSettings& Settings) const;
	/** Launches due builds, runs them and publishes their results until nothing is pending. */
	void BuildUntilIdle() const;
	/** Runs the launched jobs and applies their results on the game thread. */
	void RunJobs() const;

	/** Spawns a debug actor at the world origin that builds only when the test asks it to. Reports failures. */
	[[nodiscard]] ACustomNavigationDebugActor* SpawnDebugActor() const;
	/** Requests the actor's region and builds until it is published. */
	void BuildDebugActor(ACustomNavigationDebugActor& Actor) const;

	[[nodiscard]] static FBox MakeRegionBounds(const FVector& Center);
	[[nodiscard]] static FCustomNavPathRequest MakePathRequest(
		const FCustomNavRegionKey& Key, const FVector& Start, const FVector& Goal);

private:
	/** Fraction of SceneHalfSize where AddDefaultTestScene places the first block. */
	static constexpr double BlockerMinX = -0.50;
	static constexpr double BlockerMaxX = -0.25;
	static constexpr double BlockerMinY = -0.50;
	static constexpr double BlockerMaxY = -0.10;
	static constexpr double BlockerHeight = 300.0;
	/** Endpoints of the default route, as fractions of SceneHalfSize: on both sides of the first block. */
	static constexpr double RouteX = -0.375;
	static constexpr double RouteStartY = -0.80;
	static constexpr double RouteGoalY = 0.15;

	void ConfigureManualBuilds() const;
	[[nodiscard]] bool HasBuildWork() const;
	[[nodiscard]] static double GetFrozenTime();

	FAutomationTestBase& Test;
	FTestWorldWrapper World;
	UCustomNavigationWorldSubsystem* Subsystem = nullptr;
	TSharedRef<FCustomNavPathTestQueue> Queue;
	TSharedRef<FCustomNavHardcodedGeometryProvider> Provider;
	FCustomNavGeometryProviderHandle ProviderHandle;
};

#endif
