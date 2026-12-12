// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Engine/AssetUserData.h"
#include "CustomNavigationMeshCollisionData.generated.h"

/**
 * Complex collision triangles of the static mesh this asset user data is added to, baked for cooked builds, where the
 * editor data they are read from is gone (see FCustomNavStaticMeshTriangleReader). Add it to the Asset User Data of
 * every mesh whose complex collision the navigation reads in a packaged game; it refreshes itself whenever the mesh is
 * saved or cooked.
 */
UCLASS(meta = (DisplayName = "Custom Navigation Collision Data"))
class CUSTOMNAVIGATIONUNREAL_API UCustomNavMeshCollisionData : public UAssetUserData
{
	GENERATED_BODY()

public:
	/** Vertices in the local space of the mesh. */
	UPROPERTY(VisibleAnywhere, Category = "Custom Navigation")
	TArray<FVector3f> Vertices;

	/** Three per triangle, wound like FCustomNavMeshTriangles. */
	UPROPERTY(VisibleAnywhere, Category = "Custom Navigation")
	TArray<int32> Indices;

#if WITH_EDITOR
	/** Reads the triangles of the outer mesh again; keeps the stored ones while the mesh cannot be read. */
	void Bake();

	virtual void PreSave(FObjectPreSaveContext SaveContext) override;
#endif
};
