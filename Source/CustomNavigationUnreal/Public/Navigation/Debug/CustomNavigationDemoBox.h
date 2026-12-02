// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CustomNavigationDemoBox.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

/**
 * Visible box for trying out FCustomNavBoxGeometryProvider: a UBoxComponent (the navigation geometry) and a cube mesh
 * that follows its extent. Add it to ACustomNavigationDebugActor::BoxSourceActors. Move, rotate, scale or resize it
 * and the debug actor rebuilds. The mesh itself is not navigation geometry.
 */
UCLASS(hidecategories = (Input, Replication, HLOD, Networking, LevelInstance, Cooking))
class CUSTOMNAVIGATIONUNREAL_API ACustomNavigationDemoBox : public AActor
{
	GENERATED_BODY()

public:
	ACustomNavigationDemoBox();

	/** Sets the box extent (unscaled half size, cm) and resizes the visual cube to match. */
	UFUNCTION(BlueprintCallable, Category = "Custom Navigation")
	void SetBoxExtent(const FVector& InExtent);

	UBoxComponent* GetBox() const { return Box; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation")
	FLinearColor Color = FLinearColor(0.6f, 0.6f, 0.65f);

protected:
	virtual void OnConstruction(const FTransform& Transform) override;

private:
	void UpdateVisual();

	/** Half size of the engine's basic cube mesh [cm]. */
	static constexpr double CubeMeshHalfSize = 50.0;

	UPROPERTY(VisibleAnywhere, Category = "Custom Navigation")
	TObjectPtr<UBoxComponent> Box;

	UPROPERTY(VisibleAnywhere, Category = "Custom Navigation")
	TObjectPtr<UStaticMeshComponent> Visual;
};
