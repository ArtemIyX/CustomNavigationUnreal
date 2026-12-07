// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Navigation/CustomNavigationMeshCollisionSource.h"

class UBodySetup;

/** Input of FCustomNavStaticMeshCollision::Extract. */
struct FCustomNavCollisionExtractParams
{
	const UBodySetup* BodySetup = nullptr;
	FTransform ComponentToWorld;
	ECustomNavMeshCollisionSource Source = ECustomNavMeshCollisionSource::Default;
	/** Obstacle-only parts (Area = Null) get solid-top volumes. */
	uint8 Area = CustomNavigation::Area::Walkable;
	/** Walkable slope of the region; the solid volume of a simple shape stops below its walkable top. */
	double MaxSlopeDegrees = 0.0;
};
