// Created by Stalker7274

#include "Data/Struct/CustomNavigationReachabilityLimits.h"
#include "Query/CustomNavigationQueryValidation.h"

bool FCustomNavReachabilityLimits::IsValid() const
{
	return FCustomNavQueryValidation::IsValidCount(MaxSearchNodes, MinSearchNodes, MaxSearchNodesLimit)
		&& FCustomNavQueryValidation::IsValidCount(MaxPolygons, 1, MaxPolygonsLimit);
}
