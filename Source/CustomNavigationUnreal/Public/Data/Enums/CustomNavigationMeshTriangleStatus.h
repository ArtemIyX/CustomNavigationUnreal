// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/** Result of FCustomNavStaticMeshTriangleReader::Read. */
enum class ECustomNavMeshTriangleStatus : uint8
{
	Success,
	/** The mesh is still being built asynchronously; read it again once it is done. */
	Compiling,
	/** The mesh has no complex collision triangles (every section has collision disabled, or no render data). */
	NoTriangles,
	/** Cooked build: no baked UCustomNavMeshCollisionData on the mesh, and its triangles are not CPU accessible. */
	NotBaked,
};
