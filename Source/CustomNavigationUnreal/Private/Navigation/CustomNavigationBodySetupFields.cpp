// Created by Stalker7274

#include "Navigation/CustomNavigationBodySetupFields.h"
#include "Navigation/CustomNavigationObjectIds.h"
// The Chaos shape headers behind this include call accessors deprecated in UE 5.6.
PRAGMA_DISABLE_DEPRECATION_WARNINGS
#include "PhysicsEngine/BodySetup.h"
PRAGMA_ENABLE_DEPRECATION_WARNINGS

ECollisionTraceFlag FCustomNavBodySetupFields::GetCollisionTraceFlag(const UBodySetup* BodySetup)
{
	if (!BodySetup)
	{
		return CTF_UseDefault;
	}
	return BodySetup->GetCollisionTraceFlag().GetValue();
}

bool FCustomNavBodySetupFields::UsesAllTriangles(const UBodySetup* BodySetup)
{
	return BodySetup && BodySetup->bMeshCollideAll;
}

uint32 FCustomNavBodySetupFields::HashGuid(const UBodySetup* BodySetup)
{
	return BodySetup ? GetTypeHash(BodySetup->BodySetupGuid) : 0;
}

uint64 FCustomNavBodySetupFields::ComputeObjectId(const UBodySetup* BodySetup)
{
	return BodySetup ? FCustomNavObjectIds::Compute(*BodySetup) : 0;
}
