// Created by Stalker7274

#include "Data/Struct/CustomNavigationPathLimits.h"

bool FCustomNavPathLimits::IsValid() const
{
	const bool bHasValidNodes = MaxSearchNodes >= MinSearchNodes && MaxSearchNodes <= MaxSearchNodesLimit;
	const bool bHasValidCorridor = MaxCorridorPolygons >= 1 && MaxCorridorPolygons <= MaxBufferEntries;
	const bool bHasValidWaypoints = MaxWaypoints >= 1 && MaxWaypoints <= MaxBufferEntries;
	return bHasValidNodes && bHasValidCorridor && bHasValidWaypoints;
}
