// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

class UBodySetup;

/**
 * The few body setup fields the core reads. PhysicsEngine/BodySetup.h pulls in the Chaos shape headers, which emit
 * deprecation warnings on UE 5.7; reading the fields here keeps that include in one translation unit. No PhysicsCore
 * type (such as ECollisionTraceFlag) appears here, so the core needs no PhysicsCore dependency of its own.
 */
class FCustomNavBodySetupFields
{
public:
	/** The body setup uses its simple shapes as complex collision (CTF_UseSimpleAsComplex). */
	[[nodiscard]] static bool UsesSimpleAsComplex(const UBodySetup* BodySetup);
	/** Collision trace flag as a number for change hashing; CTF_UseDefault's value when there is no body setup. */
	[[nodiscard]] static uint8 GetTraceFlagValue(const UBodySetup* BodySetup);
	/** bMeshCollideAll: read every triangle of the mesh, not only those of sections with collision. */
	[[nodiscard]] static bool UsesAllTriangles(const UBodySetup* BodySetup);
	/** Hash of the body setup's guid, 0 when there is none. */
	[[nodiscard]] static uint32 HashGuid(const UBodySetup* BodySetup);
	/** FCustomNavObjectIds of the body setup, 0 when there is none. */
	[[nodiscard]] static uint64 ComputeObjectId(const UBodySetup* BodySetup);

private:
	/** The body setup's trace flag with CTF_UseDefault replaced by the project default. */
	[[nodiscard]] static uint8 ResolveTraceFlag(const UBodySetup& BodySetup);
};
