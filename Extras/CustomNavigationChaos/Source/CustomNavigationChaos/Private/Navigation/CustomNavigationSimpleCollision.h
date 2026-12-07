// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

struct FCustomNavConvexPart;
struct FCustomNavSimpleCollisionParams;
struct FCustomNavStaticMeshGeometry;
struct FKAggregateGeom;
class UBodySetup;

/**
 * Converts the simple collision shapes of a body setup into world-space triangles. Game thread only: it reads the body
 * setup.
 *
 * Boxes, spheres and capsules are scaled with GetFinalScaled, the call the physics engine makes when it creates their
 * geometry, so a non-uniformly scaled sphere or capsule stays round like the real body. Convex hulls are transformed by
 * their element transform and then by the component scale as matrices, like the scaled physics convex. Each shape is
 * wound outward and gets a solid volume (FCustomNavConvexSolid). Shapes with collision disabled are skipped.
 *
 * The work is split in two so the scaled shapes can be cached per body setup and scale (FCustomNavSimplePartsCache):
 * BuildParts depends on the body setup and the scale only, AppendParts places them for one component.
 */
class FCustomNavSimpleCollision
{
public:
	/** Replaces OutParts with the enabled simple shapes of BodySetup at Scale3D. */
	static void BuildParts(const UBodySetup& BodySetup, const FVector& Scale3D, TArray<FCustomNavConvexPart>& OutParts);

	/** Appends Parts rotated and moved by the component transform, each with its solid volume. */
	static void AppendParts(TConstArrayView<FCustomNavConvexPart> Parts, const FCustomNavSimpleCollisionParams& Params,
		FCustomNavStaticMeshGeometry& OutGeometry);

	/** Changes when the simple collision is edited: element count, enabled elements, outline. */
	[[nodiscard]] static uint64 ComputeStamp(const FKAggregateGeom& AggGeom);

	/** Simple elements of a kind that cannot be converted (tapered capsules, level sets, skinned shapes). */
	[[nodiscard]] static int32 CountUnsupportedElements(const FKAggregateGeom& AggGeom);

private:
	/** One convex shape in its element frame. */
	struct FPart
	{
		TConstArrayView<FVector> LocalVertices;
		TConstArrayView<int32> LocalIndices;
		FMatrix ElementToComponent = FMatrix::Identity;
	};

	/** FKBoxElem stores full sizes. */
	static constexpr double HalfSize = 0.5;

	static void AddBoxes(
		const FKAggregateGeom& AggGeom, const FVector& Scale3D, TArray<FCustomNavConvexPart>& OutParts);
	static void AddSpheres(
		const FKAggregateGeom& AggGeom, const FVector& Scale3D, TArray<FCustomNavConvexPart>& OutParts);
	static void AddCapsules(
		const FKAggregateGeom& AggGeom, const FVector& Scale3D, TArray<FCustomNavConvexPart>& OutParts);
	static void AddConvexes(
		const FKAggregateGeom& AggGeom, const FVector& Scale3D, TArray<FCustomNavConvexPart>& OutParts);
	/** Transforms one shape into the unscaled component frame and orients it outward. */
	static void AddPart(const FPart& Part, TArray<FCustomNavConvexPart>& OutParts);
	static void AppendPart(const FCustomNavConvexPart& Part, const FCustomNavSimpleCollisionParams& Params,
		FCustomNavStaticMeshGeometry& OutGeometry);
	static void AppendEnabledFlags(const FKAggregateGeom& AggGeom, TArray<uint8>& OutFlags);
};
