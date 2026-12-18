// Created by Stalker7274

#include "Data/Struct/CustomNavigationQueryStart.h"
#include "Query/CustomNavigationQueryValidation.h"

bool FCustomNavQueryStart::IsValid() const
{
	return !Location.ContainsNaN() && FCustomNavQueryValidation::IsValidExtent(ProjectionExtent);
}
