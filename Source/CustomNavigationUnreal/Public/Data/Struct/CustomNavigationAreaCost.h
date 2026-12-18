// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/CustomNavigationConstants.h"

/** Cost multiplier of one area for a reachability search. Areas without an entry cost 1 per centimetre. */
struct FCustomNavAreaCost
{
	using FAreaId = uint8;
	using FCost = float;

	static constexpr FCost DefaultCost = 1.f;

	/** Walkable area id, 1..CustomNavigation::Area::Max. */
	FAreaId Area = CustomNavigation::Area::Walkable;
	/** Cost of one centimetre travelled in the area; finite and positive. */
	FCost Cost = DefaultCost;
};
