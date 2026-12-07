// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationSolidVolume.h"
#include "Navigation/CustomNavigationCollisionKind.h"

/** Output of FCustomNavStaticMeshCollision::Extract, in world space. */
struct FCustomNavCollisionGeometry
{
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	TArray<FCustomNavSolidVolume> SolidVolumes;
	ECustomNavCollisionKind Kind = ECustomNavCollisionKind::None;
	/** Default source on a mesh without simple shapes: complex collision was used instead. */
	bool bFellBackToComplex = false;
	/** Simple elements of a kind that cannot be converted (tapered capsules, level sets, skinned shapes). */
	int32 NumUnsupportedElements = 0;
};
