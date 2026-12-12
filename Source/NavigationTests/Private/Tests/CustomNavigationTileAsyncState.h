// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Tests/AutomationCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

class UCustomNavigationWorldSubsystem;

/** State a tiled build on the default worker shares with the latent command that waits for it. */
struct FCustomNavTileAsyncState
{
	FTestWorldWrapper World;
	UCustomNavigationWorldSubsystem* Subsystem = nullptr;
	FCustomNavRegionKey Key;
	FVector Center = FVector::ZeroVector;
	uint64 Revision = 0;
	double StartSeconds = 0.0;
};

#endif
