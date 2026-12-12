// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Tests/CustomNavigationTestMeshProvider.h"

#if WITH_DEV_AUTOMATION_TESTS

class UStaticMeshComponent;
struct FCustomNavGeometryChunk;

/** A test world with one component whose generated triangles are collected through the static mesh provider. */
class FCustomNavMeshCropTestEnv
{
public:
	static constexpr EAutomationTestFlags Flags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	static constexpr int32 RandomSeed = 7274;

	explicit FCustomNavMeshCropTestEnv(FAutomationTestBase& InTest);

	[[nodiscard]] bool Init();

	[[nodiscard]] FCustomNavTestMeshProvider& GetProvider() { return Provider; }
	[[nodiscard]] UStaticMeshComponent& GetComponent() const;

	/** One collection of the component for KeepBounds (invalid = whole mesh); an empty chunk when nothing was sent. */
	[[nodiscard]] FCustomNavGeometryChunk Collect(const FBox& KeepBounds);
	/** Collects like Collect, adds the indices it was sent to InOutIndices and returns the time it took [ms]. */
	[[nodiscard]] double MeasureCollect(const FBox& KeepBounds, int64& InOutIndices);
	/** Collects the whole mesh, then expects random crops to equal a scan of all its triangles. */
	void TestRandomCrops(const FString& What);

private:
	FAutomationTestBase& Test;
	FTestWorldWrapper World;
	TWeakObjectPtr<UStaticMeshComponent> Component;
	FCustomNavTestMeshProvider Provider;
};

#endif
