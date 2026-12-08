// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

namespace CustomNavRecast
{
class dtNavMesh;
}

/** Frees a Detour navmesh with dtFreeNavMesh, for TUniquePtr. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavDetourNavMeshDeleter
{
	void operator()(CustomNavRecast::dtNavMesh* NavMesh) const;
};
