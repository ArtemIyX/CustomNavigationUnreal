// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationMeshCollisionSource.h"
#include "Navigation/CustomNavigationTypes.h"

class UBodySetup;
class UStaticMesh;
class UStaticMeshComponent;

/** One registered static mesh component as FCustomNavStaticMeshProviderBase reads it on the game thread. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavStaticMeshSource
{
	const UStaticMeshComponent* Component = nullptr;
	UStaticMesh* Mesh = nullptr;
	const UBodySetup* BodySetup = nullptr;
	FTransform ComponentToWorld;
	FCustomNavSourceKey Key;
	ECustomNavMeshCollisionSource CollisionSource = ECustomNavMeshCollisionSource::Default;
	/** Area id of the triangles; Null makes them obstacle only. */
	uint8 Area = CustomNavigation::Area::Walkable;
	/** The backend returns only the complex triangles for this source (see ExtractsComplexOnly). */
	uint8 bIsComplexOnly : 1 = false;
};
