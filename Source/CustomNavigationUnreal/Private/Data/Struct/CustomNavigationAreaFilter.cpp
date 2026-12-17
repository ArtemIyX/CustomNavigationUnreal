// Created by Stalker7274

#include "Data/Struct/CustomNavigationAreaFilter.h"
#include "Data/CustomNavigationConstants.h"

void FCustomNavAreaFilter::ExcludeArea(const FAreaId Area)
{
	// The mask has no bit past Area::Max, and a shift that wide is undefined.
	if (!ensureMsgf(
			Area <= CustomNavigation::Area::Max, TEXT("Area id %d is above %d"), Area, CustomNavigation::Area::Max))
	{
		return;
	}
	ExcludedAreas |= FAreaMask{1} << Area;
}

bool FCustomNavAreaFilter::IsAreaExcluded(const FAreaId Area) const
{
	return Area <= CustomNavigation::Area::Max && ((ExcludedAreas >> Area) & FAreaMask{1}) != 0;
}
