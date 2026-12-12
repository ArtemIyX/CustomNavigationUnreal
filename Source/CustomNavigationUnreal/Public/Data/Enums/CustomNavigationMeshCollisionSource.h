// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationMeshCollisionSource.generated.h"

/** Which collision of a static mesh FCustomNavStaticMeshGeometryProvider turns into navigation geometry. */
UENUM(BlueprintType)
enum class ECustomNavMeshCollisionSource : uint8
{
	/**
	 * Like the engine navmesh: complex (per-poly) collision when the body setup uses complex as simple, otherwise the
	 * simple shapes. A mesh without simple shapes falls back to its complex collision (Info diagnostic).
	 */
	Default,
	/** Only the simple shapes (boxes, spheres, capsules, convex hulls). */
	SimpleOnly,
	/** Only the complex (per-poly) triangle collision. */
	ComplexOnly,
};
