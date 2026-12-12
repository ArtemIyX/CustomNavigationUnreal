// Created by Stalker7274

#include "Data/Struct/CustomNavigationPathRequest.h"

const FVector FCustomNavPathRequest::DefaultProjectionExtent(50.0, 50.0, 250.0);

bool FCustomNavPathRequest::IsValid() const
{
	if (Key.RegionId.IsNone())
	{
		return false;
	}
	if (Start.ContainsNaN() || Goal.ContainsNaN() || ProjectionExtent.ContainsNaN())
	{
		return false;
	}
	if (ProjectionExtent.GetMin() <= 0.0 || ProjectionExtent.GetMax() > MaxProjectionExtent)
	{
		return false;
	}
	return Limits.IsValid();
}
