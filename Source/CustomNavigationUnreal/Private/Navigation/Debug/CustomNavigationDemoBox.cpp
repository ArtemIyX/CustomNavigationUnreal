// Created by Stalker7274

#include "Navigation/Debug/CustomNavigationDemoBox.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(CustomNavigationDemoBox)

ACustomNavigationDemoBox::ACustomNavigationDemoBox()
{
	PrimaryActorTick.bCanEverTick = false;

	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(CubeMeshHalfSize));
	Box->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	Box->SetCanEverAffectNavigation(false);
	Box->ShapeColor = FColor(255, 170, 40);
	RootComponent = Box;

	Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Visual"));
	Visual->SetupAttachment(Box);
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (CubeMesh.Succeeded())
	{
		Visual->SetStaticMesh(CubeMesh.Object);
	}
	if (ShapeMaterial.Succeeded())
	{
		Visual->SetMaterial(0, ShapeMaterial.Object);
	}
}

void ACustomNavigationDemoBox::SetBoxExtent(const FVector& InExtent)
{
	Box->SetBoxExtent(InExtent.ComponentMax(FVector::ZeroVector));
	UpdateVisual();
}

void ACustomNavigationDemoBox::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateVisual();
}

void ACustomNavigationDemoBox::UpdateVisual()
{
	Visual->SetRelativeScale3D(Box->GetUnscaledBoxExtent() / CubeMeshHalfSize);
	UMaterialInstanceDynamic* Material = Visual->CreateAndSetMaterialInstanceDynamic(0);
	if (Material)
	{
		Material->SetVectorParameterValue(TEXT("Color"), Color);
	}
}
