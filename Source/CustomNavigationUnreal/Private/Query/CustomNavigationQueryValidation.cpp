// Created by Stalker7274

#include "Query/CustomNavigationQueryValidation.h"
#include "Data/Struct/CustomNavigationPathRequest.h"
#include "Data/Struct/CustomNavigationRegionKey.h"

bool FCustomNavQueryValidation::IsValidKey(const FCustomNavRegionKey& Key)
{
	return !Key.RegionId.IsNone();
}

bool FCustomNavQueryValidation::IsValidExtent(const FVector& Extent)
{
	if (Extent.ContainsNaN())
	{
		return false;
	}
	return Extent.GetMin() > 0.0 && Extent.GetMax() <= FCustomNavPathRequest::MaxProjectionExtent;
}

bool FCustomNavQueryValidation::IsValidCount(const int32 Count, const int32 Min, const int32 Max)
{
	return Count >= Min && Count <= Max;
}
