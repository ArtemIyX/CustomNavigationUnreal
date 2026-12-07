// Created by Stalker7274

#pragma once

/**
 * INTERNAL: exported only for automation tests. Not a stable API.
 */

#include "CoreMinimal.h"

/** FCustomNavSolidVolume converted to Recast local space (see FCustomNavBuildSnapshot). */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavSnapshotVolume
{
	/** x,y,z triples in Recast local space; y is unused (0). */
	TArray<float> Footprint;
	/** Bottom of the solid along Recast Y [cm]. */
	float MinY = 0.f;
	/** Top of the solid along Recast Y [cm]. */
	float MaxY = 0.f;
	/** The top surface is removed too (see FCustomNavSolidVolume::bSolidTop). */
	bool bSolidTop = false;
	/**
	 * Non-vertical planes of FCustomNavSolidVolume::Planes as heights over the Recast x/z plane: (A, B, C) bounds the
	 * inside to y <= A * x + B * z + C (upper) or y >= A * x + B * z + C (lower). Empty for a prism.
	 */
	TArray<FVector3f> UpperSurfaces;
	TArray<FVector3f> LowerSurfaces;

	bool HasSurfaces() const { return UpperSurfaces.Num() > 0 || LowerSurfaces.Num() > 0; }

	int32 NumFootprintVertices() const { return Footprint.Num() / 3; }
};
