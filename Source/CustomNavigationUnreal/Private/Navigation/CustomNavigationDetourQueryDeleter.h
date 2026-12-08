// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

namespace CustomNavRecast
{
class dtNavMeshQuery;
}

/** Frees a Detour query with dtFreeNavMeshQuery, for TUniquePtr. */
struct FCustomNavDetourQueryDeleter
{
	void operator()(CustomNavRecast::dtNavMeshQuery* Query) const;
};
