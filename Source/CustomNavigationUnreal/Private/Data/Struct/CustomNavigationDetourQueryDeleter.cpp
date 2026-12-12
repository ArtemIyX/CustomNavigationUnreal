// Created by Stalker7274

#include "Data/Struct/CustomNavigationDetourQueryDeleter.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMeshQuery.h"
THIRD_PARTY_INCLUDES_END

void FCustomNavDetourQueryDeleter::operator()(CustomNavRecast::dtNavMeshQuery* Query) const
{
	CustomNavRecast::dtFreeNavMeshQuery(Query);
}
