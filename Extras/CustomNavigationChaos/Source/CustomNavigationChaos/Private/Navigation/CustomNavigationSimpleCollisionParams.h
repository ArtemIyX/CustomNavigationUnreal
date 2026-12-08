// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationTypes.h"

/** Where FCustomNavSimpleCollision::AppendParts places the shapes of one component. */
struct FCustomNavSimpleCollisionParams
{
	FTransform ComponentToWorld;
	/** Obstacle-only shapes (Area = Null) get solid-top volumes. */
	uint8 Area = CustomNavigation::Area::Walkable;
};
