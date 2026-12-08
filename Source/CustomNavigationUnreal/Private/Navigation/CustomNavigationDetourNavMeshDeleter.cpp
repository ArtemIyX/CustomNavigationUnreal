// Created by Stalker7274

#include "Navigation/Internal/CustomNavigationDetourNavMeshDeleter.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
THIRD_PARTY_INCLUDES_END

void FCustomNavDetourNavMeshDeleter::operator()(CustomNavRecast::dtNavMesh* NavMesh) const
{
	CustomNavRecast::dtFreeNavMesh(NavMesh);
}
