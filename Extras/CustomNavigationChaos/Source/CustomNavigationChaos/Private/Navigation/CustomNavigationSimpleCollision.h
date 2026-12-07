// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

struct FCustomNavSimpleCollisionParams;
struct FCustomNavStaticMeshGeometry;
struct FKAggregateGeom;

/**
 * Converts the simple collision shapes of a body setup into world-space triangles. Game thread only: it reads the body
 * setup.
 *
 * Boxes, spheres and capsules are scaled with GetFinalScaled, the call the physics engine makes when it creates their
 * geometry, so a non-uniformly scaled sphere or capsule stays round like the real body. Convex hulls are transformed by
 * their element transform and then by the component transform as matrices, like the scaled physics convex. Each shape
 * is wound outward and gets a solid volume (FCustomNavConvexSolid). Shapes with collision disabled are skipped.
 */
class FCustomNavSimpleCollision
{
public:
	/** Appends the enabled simple shapes to OutGeometry. */
	static void Extract(const FCustomNavSimpleCollisionParams& Params, FCustomNavStaticMeshGeometry& OutGeometry);

	/** Simple elements of a kind that cannot be converted (tapered capsules, level sets, skinned shapes). */
	[[nodiscard]] static int32 CountUnsupportedElements(const FKAggregateGeom& AggGeom);

private:
	/** One convex shape in its element frame. */
	struct FPart
	{
		TConstArrayView<FVector> LocalVertices;
		TConstArrayView<int32> LocalIndices;
		FMatrix ElementToWorld = FMatrix::Identity;
	};

	/** FKBoxElem stores full sizes. */
	static constexpr double HalfSize = 0.5;

	static void AddBoxes(const FCustomNavSimpleCollisionParams& Params, FCustomNavStaticMeshGeometry& OutGeometry);
	static void AddSpheres(const FCustomNavSimpleCollisionParams& Params, FCustomNavStaticMeshGeometry& OutGeometry);
	static void AddCapsules(const FCustomNavSimpleCollisionParams& Params, FCustomNavStaticMeshGeometry& OutGeometry);
	static void AddConvexes(const FCustomNavSimpleCollisionParams& Params, FCustomNavStaticMeshGeometry& OutGeometry);
	/** Appends one convex part, orients it outward and adds its solid volume. */
	static void AddConvexPart(
		const FPart& Part, const FCustomNavSimpleCollisionParams& Params, FCustomNavStaticMeshGeometry& OutGeometry);
	/** Component transform without its scale, which GetFinalScaled has already applied to the shape. */
	[[nodiscard]] static FTransform MakeRigidComponentToWorld(const FTransform& ComponentToWorld);
};
