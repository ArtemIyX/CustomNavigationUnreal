// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/**
 * Inside of a closed solid: a vertical prism over a convex footprint, in Unreal world space [cm].
 *
 * Recast rasterizes surfaces, not volumes: a floor that runs under a closed box stays walkable inside it, with the box
 * top as its ceiling. Walkable spans whose surface lies inside the prism are removed after erosion, so the inside of
 * the solid never becomes navmesh. The top surface of the solid itself stays walkable, unless bSolidTop is set.
 *
 * Without Planes the solid is the whole prism. With them it is the convex body they bound, tested per column, so the
 * floor under a rounded or sloped bottom (a sphere, a capsule, a wedge) stays walkable outside the body.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavSolidVolume
{
	/** Convex footprint in the XY plane, either winding. At least 3 points. */
	TArray<FVector2D> Footprint;
	/** Bottom of the solid [cm]. */
	double MinZ = 0.0;
	/** Top of the solid [cm]. */
	double MaxZ = 0.0;
	/**
	 * The top surface is removed too, and the floor around the solid keeps the agent radius away from it, as around
	 * a wall. Set for obstacle-only boxes, whose top would otherwise become walkable when it is within step height.
	 */
	bool bSolidTop = false;
	/**
	 * Outward planes of a convex solid, optional: the inside is where FPlane::PlaneDot <= 0. When set, Footprint is the
	 * outline of the body seen from above and MinZ / MaxZ its lowest and highest points.
	 */
	TArray<FPlane> Planes;

	bool Equals(const FCustomNavSolidVolume& Other) const;
};
