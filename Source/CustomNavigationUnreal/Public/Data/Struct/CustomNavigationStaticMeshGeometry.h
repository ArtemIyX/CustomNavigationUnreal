// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationSolidVolume.h"

/** What one static mesh component contributes, in world space, wound like the collector expects. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavStaticMeshGeometry
{
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	TArray<FCustomNavSolidVolume> SolidVolumes;
};
