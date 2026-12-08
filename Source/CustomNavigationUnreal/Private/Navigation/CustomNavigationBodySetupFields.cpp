// Created by Stalker7274

#include "Navigation/CustomNavigationBodySetupFields.h"
#include "Navigation/CustomNavigationObjectIds.h"
// The Chaos shape headers behind this include call accessors deprecated in UE 5.6.
PRAGMA_DISABLE_DEPRECATION_WARNINGS
#include "PhysicsEngine/BodySetup.h"
PRAGMA_ENABLE_DEPRECATION_WARNINGS
#include "PhysicsEngine/PhysicsSettings.h"

bool FCustomNavBodySetupFields::UsesSimpleAsComplex(const UBodySetup* BodySetup)
{
	return BodySetup && ResolveTraceFlag(*BodySetup) == static_cast<uint8>(CTF_UseSimpleAsComplex);
}

uint8 FCustomNavBodySetupFields::GetTraceFlagValue(const UBodySetup* BodySetup)
{
	if (!BodySetup)
	{
		return static_cast<uint8>(CTF_UseDefault);
	}
	return ResolveTraceFlag(*BodySetup);
}

uint8 FCustomNavBodySetupFields::ResolveTraceFlag(const UBodySetup& BodySetup)
{
	// UBodySetupCore::GetCollisionTraceFlag is exported by PhysicsCore. Resolving the same fields here, with the
	// settings class Engine exports, keeps the core without a PhysicsCore link dependency.
	const ECollisionTraceFlag Flag = BodySetup.CollisionTraceFlag.GetValue();
	if (Flag != CTF_UseDefault)
	{
		return static_cast<uint8>(Flag);
	}
	return static_cast<uint8>(GetDefault<UPhysicsSettings>()->DefaultShapeComplexity.GetValue());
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
