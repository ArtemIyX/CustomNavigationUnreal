// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationConvexPart.h"
#include "Navigation/CustomNavigationSimplePartsKey.h"

class UBodySetup;

/**
 * Simple collision shapes per body setup and scale, so components that share a mesh tessellate its spheres and
 * capsules and index its convex hulls once. Game thread only.
 */
class FCustomNavSimplePartsCache
{
public:
	/** The shapes of BodySetup at Scale3D, built on first use. Valid until the next call. */
	[[nodiscard]] TConstArrayView<FCustomNavConvexPart> FindOrBuild(
		const UBodySetup& BodySetup, const FVector& Scale3D);

private:
	/** Entries of edited or unloaded body setups are not tracked one by one; the cache starts over past this size. */
	static constexpr int32 MaxEntries = 512;

	TMap<FCustomNavSimplePartsKey, TArray<FCustomNavConvexPart>> PartsByKey;
};
