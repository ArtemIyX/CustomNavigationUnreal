// Created by Stalker7274

#include "Data/Struct/CustomNavigationRaycastRequest.h"
#include "Query/CustomNavigationQueryValidation.h"

bool FCustomNavRaycastRequest::IsValid() const
{
	if (!FCustomNavQueryValidation::IsValidKey(Key) || !Start.IsValid() || End.ContainsNaN())
	{
		return false;
	}
	return FCustomNavQueryValidation::IsValidCount(MaxVisitedPolygons, 1, MaxVisitedPolygonsLimit);
}
