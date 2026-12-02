// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/**
 * Inside of a closed solid: a vertical prism over a convex footprint, in Unreal world space [cm].
 *
 * Recast rasterizes surfaces, not volumes: a floor that runs under a closed box stays walkable inside it, with the box
 * top as its ceiling. Walkable spans whose surface lies inside the prism are removed after erosion, so the inside of
 * the solid never becomes navmesh. The top surface of the solid itself stays walkable.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavSolidVolume
{
	/** Convex footprint in the XY plane, either winding. At least 3 points. */
	TArray<FVector2D> Footprint;
	/** Bottom of the solid [cm]. */
	double MinZ = 0.0;
	/** Top of the solid [cm]. */
	double MaxZ = 0.0;

	bool Equals(const FCustomNavSolidVolume& Other) const;
};
