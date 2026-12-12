// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/**
 * Complex collision triangles of a static mesh asset in its local space, wound so that CrossProduct(B - A, C - A)
 * points out of the surface (the collector's winding).
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavMeshTriangles
{
	TArray<FVector3f> Vertices;
	TArray<int32> Indices;
	/** Bounds of Vertices; invalid when there are none. */
	FBox Bounds = FBox(ForceInit);
};
