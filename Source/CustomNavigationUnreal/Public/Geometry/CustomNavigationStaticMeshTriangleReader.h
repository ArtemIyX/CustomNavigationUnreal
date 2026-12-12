// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationMeshTriangleStatus.h"

class UStaticMesh;
struct FCustomNavMeshTriangles;

/**
 * Reads the triangles the complex collision of a static mesh is cooked from, without the physics engine: the same
 * UStaticMesh::GetPhysicsTriMeshData call the physics cooking makes, so the custom complex collision mesh, the
 * collision LOD, per-section collision flags and bMeshCollideAll of the body setup are honoured.
 *
 * In the editor the triangles are read live. A cooked build has no editor data to read them from, so it uses the
 * triangles baked into a UCustomNavMeshCollisionData asset user data of the mesh, and reads live only from a mesh with
 * Allow CPU Access. Game thread only.
 */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavStaticMeshTriangleReader
{
public:
	[[nodiscard]] static ECustomNavMeshTriangleStatus Read(UStaticMesh& Mesh, FCustomNavMeshTriangles& OutTriangles);

	/** Live read. False when the mesh has no triangles or its render data cannot be read now. */
	[[nodiscard]] static bool ReadLive(UStaticMesh& Mesh, FCustomNavMeshTriangles& OutTriangles);

	/** Triangles of the mesh's UCustomNavMeshCollisionData. False when there is none or it holds no valid triangle. */
	[[nodiscard]] static bool ReadBaked(const UStaticMesh& Mesh, FCustomNavMeshTriangles& OutTriangles);

	/** True when ReadLive can run now: the mesh and its complex collision mesh are built and have render data. */
	[[nodiscard]] static bool CanReadLive(const UStaticMesh& Mesh);

	/** True while the mesh or the mesh its complex collision is read from is being built asynchronously. */
	[[nodiscard]] static bool IsCompiling(const UStaticMesh& Mesh);

	/** Value that changes whenever the triangles Read returns may change (rebuild, collision settings, baked data). */
	[[nodiscard]] static uint64 ComputeStamp(const UStaticMesh& Mesh);

	/** Makes Read take the cooked-build path in the editor, for automation tests. */
	static void SetSimulateCookedBuild(bool bInSimulate);

private:
	[[nodiscard]] static bool IsCookedRead();
	[[nodiscard]] static const UStaticMesh& GetTriangleSourceMesh(const UStaticMesh& Mesh);
	static void ComputeBounds(FCustomNavMeshTriangles& InOutTriangles);

	static bool bSimulateCookedBuild;
};
