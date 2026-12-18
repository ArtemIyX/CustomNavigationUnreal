// Created by Stalker7274

#include "Data/Struct/CustomNavigationReachabilityRequest.h"
#include "Query/CustomNavigationQueryValidation.h"

bool FCustomNavReachabilityRequest::IsValid() const
{
	if (!FCustomNavQueryValidation::IsValidKey(Key) || !Start.IsValid() || !Limits.IsValid())
	{
		return false;
	}
	if (!FMath::IsFinite(MaxCost) || MaxCost < 0.f || AreaCosts.Num() > MaxAreaCosts)
	{
		return false;
	}
	for (const FCustomNavAreaCost& AreaCost : AreaCosts)
	{
		const bool bIsWalkableArea =
			AreaCost.Area > CustomNavigation::Area::Null && AreaCost.Area <= CustomNavigation::Area::Max;
		if (!bIsWalkableArea || !FMath::IsFinite(AreaCost.Cost) || AreaCost.Cost <= 0.f)
		{
			return false;
		}
	}
	return true;
}
