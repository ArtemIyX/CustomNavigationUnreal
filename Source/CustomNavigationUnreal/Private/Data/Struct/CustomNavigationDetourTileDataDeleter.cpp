// Created by Stalker7274

#include "Data/Struct/CustomNavigationDetourTileDataDeleter.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourAlloc.h"
THIRD_PARTY_INCLUDES_END

void FCustomNavDetourTileDataDeleter::operator()(uint8* Data) const
{
	CustomNavRecast::dtFree(Data);
}
