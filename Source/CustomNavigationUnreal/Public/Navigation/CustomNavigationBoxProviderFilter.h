// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationTypes.h"
#include "CustomNavigationBoxProviderFilter.generated.h"

/** Which registered box components FCustomNavBoxGeometryProvider uses, and how. */
USTRUCT(BlueprintType)
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavBoxProviderFilter
{
	GENERATED_BODY()

	/** Skip boxes whose collision is disabled (NoCollision), such as trigger-less helper volumes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation")
	bool bSkipWithoutCollision = true;

	/** Skip boxes that are hidden in game. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation")
	bool bSkipHiddenInGame = false;

	/** Area id of the box triangles: 1..63 walkable (63 = default), 0 = obstacle only. */
	UPROPERTY(
		EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation", meta = (ClampMin = "0", ClampMax = "63"))
	uint8 Area = CustomNavigation::Area::Walkable;
};
