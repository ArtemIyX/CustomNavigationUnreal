// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

class UCustomNavigationWorldSubsystem;

/**
 * Records every finished build of one region, so a test can prove that a batch published once and never an
 * intermediate mixture. Must not outlive the subsystem it listens to.
 */
class FCustomNavTileBuildListener
{
public:
	FCustomNavTileBuildListener(UCustomNavigationWorldSubsystem& InSubsystem, const FCustomNavRegionKey& InKey);
	~FCustomNavTileBuildListener();

	FCustomNavTileBuildListener(const FCustomNavTileBuildListener&) = delete;
	FCustomNavTileBuildListener& operator=(const FCustomNavTileBuildListener&) = delete;

	/** Successful and failed builds alike. */
	int32 GetNumFinished() const { return NumFinished; }
	/** Revisions published, in order. */
	const TArray<uint64>& GetPublishedRevisions() const { return PublishedRevisions; }
	void Reset();

private:
	void OnBuildFinished(const FCustomNavRegionKey& FinishedKey, const FCustomNavRegionStatus& Status);

	UCustomNavigationWorldSubsystem& Subsystem;
	FCustomNavRegionKey Key;
	FDelegateHandle Handle;
	TArray<uint64> PublishedRevisions;
	int32 NumFinished = 0;
};

#endif
