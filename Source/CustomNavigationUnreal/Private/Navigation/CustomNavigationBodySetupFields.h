// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "BodySetupEnums.h"

class UBodySetup;

/**
 * The few body setup fields the core reads. PhysicsEngine/BodySetup.h pulls in the Chaos shape headers, which emit
 * deprecation warnings on UE 5.7; reading the fields here keeps that include in one translation unit.
 */
class FCustomNavBodySetupFields
{
public:
	/** CTF_UseDefault when there is no body setup. */
	[[nodiscard]] static ECollisionTraceFlag GetCollisionTraceFlag(const UBodySetup* BodySetup);
	/** bMeshCollideAll: read every triangle of the mesh, not only those of sections with collision. */
	[[nodiscard]] static bool UsesAllTriangles(const UBodySetup* BodySetup);
	/** Hash of the body setup's guid, 0 when there is none. */
	[[nodiscard]] static uint32 HashGuid(const UBodySetup* BodySetup);
	/** FCustomNavObjectIds of the body setup, 0 when there is none. */
	[[nodiscard]] static uint64 ComputeObjectId(const UBodySetup* BodySetup);
};
