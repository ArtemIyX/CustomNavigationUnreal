// Created by Stalker7274

#include "Data/Struct/CustomNavigationProjectionRequest.h"
#include "Query/CustomNavigationQueryValidation.h"

bool FCustomNavProjectionRequest::IsValid() const
{
	return FCustomNavQueryValidation::IsValidKey(Key) && !Point.ContainsNaN()
		&& FCustomNavQueryValidation::IsValidExtent(Extent);
}
