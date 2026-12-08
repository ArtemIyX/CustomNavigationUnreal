// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Navigation/CustomNavigationMeshCollisionSource.h"
#include "CustomNavigationStaticMeshProviderFilter.generated.h"

/** Which registered static mesh components FCustomNavStaticMeshGeometryProvider uses, and how. */
USTRUCT(BlueprintType)
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavStaticMeshProviderFilter
{
	GENERATED_BODY()

	/** Skip components whose collision is disabled (NoCollision), such as purely visual meshes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation")
	bool bSkipWithoutCollision = true;

	/** Skip components that are hidden in game. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation")
	bool bSkipHiddenInGame = false;

	/** Which collision of the mesh is used. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation")
	ECustomNavMeshCollisionSource CollisionSource = ECustomNavMeshCollisionSource::Default;

	/** Area id of the mesh triangles: 1..63 walkable (63 = default), 0 = obstacle only. */
	UPROPERTY(
		EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation", meta = (ClampMin = "0", ClampMax = "63"))
	uint8 Area = CustomNavigation::Area::Walkable;
};
