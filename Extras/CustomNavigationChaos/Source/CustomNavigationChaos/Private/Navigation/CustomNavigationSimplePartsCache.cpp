// Created by Stalker7274

#include "Navigation/CustomNavigationSimplePartsCache.h"
#include "Navigation/CustomNavigationSimpleCollision.h"
// The Chaos shape headers behind this include call accessors deprecated in UE 5.6.
PRAGMA_DISABLE_DEPRECATION_WARNINGS
#include "PhysicsEngine/BodySetup.h"
PRAGMA_ENABLE_DEPRECATION_WARNINGS

TConstArrayView<FCustomNavConvexPart> FCustomNavSimplePartsCache::FindOrBuild(
	const UBodySetup& BodySetup, const FVector& Scale3D)
{
	const FCustomNavSimplePartsKey Key{
		FObjectKey(&BodySetup), FCustomNavSimpleCollision::ComputeStamp(BodySetup.AggGeom), Scale3D};
	if (const TArray<FCustomNavConvexPart>* Found = PartsByKey.Find(Key))
	{
		return *Found;
	}
	if (PartsByKey.Num() >= MaxEntries)
	{
		PartsByKey.Reset();
	}
	TArray<FCustomNavConvexPart>& Parts = PartsByKey.Add(Key);
	FCustomNavSimpleCollision::BuildParts(BodySetup, Scale3D, Parts);
	return Parts;
}
