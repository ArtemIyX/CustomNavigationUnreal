// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationTypes.h"

class UBodySetup;

/** Input of FCustomNavSimpleCollision::Extract. */
struct FCustomNavSimpleCollisionParams
{
	const UBodySetup* BodySetup = nullptr;
	FTransform ComponentToWorld;
	/** Obstacle-only shapes (Area = Null) get solid-top volumes. */
	uint8 Area = CustomNavigation::Area::Walkable;
};
