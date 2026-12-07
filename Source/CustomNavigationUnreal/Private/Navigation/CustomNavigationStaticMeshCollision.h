// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

class UBodySetup;
struct FCustomNavCollisionExtractParams;
struct FCustomNavCollisionGeometry;
struct FKAggregateGeom;

namespace Chaos
{
class FTriangleMeshImplicitObject;
}

/**
 * Converts the collision of a body setup into world-space triangles. Game thread only: it reads the body setup.
 *
 * Simple shapes: boxes, spheres, capsules (tessellated, 16 segments) and convex hulls, each transformed by its element
 * transform and then by the component transform as matrices, like the engine navmesh export, and wound outward. Each
 * gets a solid volume (FCustomNavConvexSolid). Elements with collision disabled are skipped. Complex collision: the
 * cooked Chaos triangle meshes of the body setup (available in packaged builds too), rewound under a mirroring
 * transform; no solid volumes.
 */
class FCustomNavStaticMeshCollision
{
public:
	/** Fills OutGeometry; Kind stays None when the body setup has none of the requested collision. */
	static void Extract(const FCustomNavCollisionExtractParams& Params, FCustomNavCollisionGeometry& OutGeometry);

	/** True if the body setup has at least one simple shape this class can convert. */
	[[nodiscard]] static bool HasSupportedSimpleShapes(const FKAggregateGeom& AggGeom);

private:
	[[nodiscard]] static bool ShouldUseComplex(const FCustomNavCollisionExtractParams& Params, bool& bOutIsFallback);
	static void AddSimpleShapes(
		const FCustomNavCollisionExtractParams& Params, FCustomNavCollisionGeometry& OutGeometry);
	static void AddBoxes(const FCustomNavCollisionExtractParams& Params, FCustomNavCollisionGeometry& OutGeometry);
	static void AddSpheres(const FCustomNavCollisionExtractParams& Params, FCustomNavCollisionGeometry& OutGeometry);
	static void AddCapsules(const FCustomNavCollisionExtractParams& Params, FCustomNavCollisionGeometry& OutGeometry);
	static void AddConvexes(const FCustomNavCollisionExtractParams& Params, FCustomNavCollisionGeometry& OutGeometry);
	/** Appends one convex part given in element space, orients it outward and adds its solid volume. */
	static void AddConvexPart(TConstArrayView<FVector> LocalVertices, TConstArrayView<int32> LocalIndices,
		const FMatrix& ElementToWorld, const FCustomNavCollisionExtractParams& Params,
		FCustomNavCollisionGeometry& OutGeometry);
	static void AddTriangleMeshes(
		const FCustomNavCollisionExtractParams& Params, FCustomNavCollisionGeometry& OutGeometry);
	static void AddTriangleMesh(const Chaos::FTriangleMeshImplicitObject& TriangleMesh,
		const FTransform& ComponentToWorld, FCustomNavCollisionGeometry& OutGeometry);
	template <typename IndexTripleType>
	static void AppendTriangleIndices(
		const TArray<IndexTripleType>& Triangles, int32 BaseVertex, bool bIsMirrored, TArray<int32>& OutIndices);
	[[nodiscard]] static int32 CountUnsupportedElements(const FKAggregateGeom& AggGeom);
	[[nodiscard]] static FMatrix MakeElementToWorld(
		const FTransform& ElementTransform, const FTransform& ComponentToWorld);
};
