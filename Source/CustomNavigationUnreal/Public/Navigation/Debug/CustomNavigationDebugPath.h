// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/** Route drawn by UCustomNavigationDebugComponent, in world space. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavDebugPath
{
	/** Requested endpoints, marked even when there is no route. */
	FVector RequestedStart = FVector::ZeroVector;
	FVector RequestedGoal = FVector::ZeroVector;
	/** Route points; empty draws only the endpoint markers. */
	TArray<FVector> Waypoints;
	FColor Color = FColor::Green;
};
