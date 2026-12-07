// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/**
 * One simple collision shape, scaled and in the frame of the unscaled component: only the component's rotation and
 * translation are left to apply. Wound outward, every index within Vertices.
 */
struct FCustomNavConvexPart
{
	TArray<FVector> Vertices;
	TArray<int32> Indices;
};
