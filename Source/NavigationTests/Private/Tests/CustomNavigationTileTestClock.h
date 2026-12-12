// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

/** UCustomNavigationWorldSubsystem::SetClockForTesting target that reads a time set by the test. */
struct FCustomNavTileTestClock
{
	/** Shared with the test, so the subsystem may keep the clock longer than the test object that advances it [s]. */
	TSharedRef<double> Time;

	double operator()() const { return *Time; }
};

#endif
