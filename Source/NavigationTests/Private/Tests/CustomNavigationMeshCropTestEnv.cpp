// Created by Stalker7274

#include "Tests/CustomNavigationMeshCropTestEnv.h"
#include "Tests/CustomNavigationTestMeshes.h"
#include "Navigation/CustomNavigationGeometryProvider.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "Math/RandomStream.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavMeshCropTestEnv::FCustomNavMeshCropTestEnv(FAutomationTestBase& InTest)
	: Test(InTest)
{
}

bool FCustomNavMeshCropTestEnv::Init()
{
	if (!World.CreateTestWorld(EWorldType::Game))
	{
		World.ForwardErrorMessages(&Test);
		return false;
	}
	AActor* Actor = World.GetTestWorld()->SpawnActor<AActor>();
	UStaticMeshComponent* NewComponent = NewObject<UStaticMeshComponent>(Actor);
	NewComponent->SetMobility(EComponentMobility::Movable);
	NewComponent->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Actor->SetRootComponent(NewComponent);
	NewComponent->RegisterComponent();
	Component = NewComponent;
	return Test.TestTrue(TEXT("Component registers"), Provider.RegisterComponent(NewComponent));
}

UStaticMeshComponent& FCustomNavMeshCropTestEnv::GetComponent() const
{
	check(Component.IsValid());
	return *Component;
}

FCustomNavGeometryChunk FCustomNavMeshCropTestEnv::Collect(const FBox& KeepBounds)
{
	FCustomNavGeometryRequest Request;
	Request.KeepBounds = KeepBounds;
	FCustomNavDiagnostics Diagnostics;
	FCustomNavGeometryCollector Collector(Diagnostics);
	const ECustomNavCollectStatus Status = Provider.CollectGeometry(Request, Collector, Diagnostics);
	Test.TestEqual(TEXT("Collection succeeds"), Status, ECustomNavCollectStatus::Success);
	return Collector.GetChunks().Num() == 1 ? Collector.GetChunks()[0] : FCustomNavGeometryChunk();
}

double FCustomNavMeshCropTestEnv::MeasureCollect(const FBox& KeepBounds, int64& InOutIndices)
{
	constexpr double MillisecondsPerSecond = 1000.0;
	const double StartSeconds = FPlatformTime::Seconds();
	InOutIndices += Collect(KeepBounds).Indices.Num();
	return (FPlatformTime::Seconds() - StartSeconds) * MillisecondsPerSecond;
}

void FCustomNavMeshCropTestEnv::TestRandomCrops(const FString& What)
{
	constexpr int32 NumBoxes = 100;
	const FCustomNavGeometryChunk Full = Collect(FBox(ForceInit));
	const FBox MeshBounds(Full.Vertices);
	FRandomStream Random(RandomSeed);
	int32 NumMismatched = 0;
	int32 NumPartial = 0;
	for (int32 Index = 0; Index < NumBoxes; ++Index)
	{
		const FBox KeepBounds = FCustomNavTestMeshes::MakeRandomBounds(Random, MeshBounds);
		const FCustomNavGeometryChunk Cropped = Collect(KeepBounds);
		const FCustomNavGeometryChunk Expected = FCustomNavTestMeshes::CropByFullScan(Full, KeepBounds);
		const bool bIsPartial = !Expected.Indices.IsEmpty() && Expected.Indices.Num() < Full.Indices.Num();
		NumMismatched += FCustomNavTestMeshes::IsSamePayload(Cropped, Expected) ? 0 : 1;
		NumPartial += bIsPartial ? 1 : 0;
	}
	Test.TestEqual(FString::Printf(TEXT("%s: crops that differ from a full scan"), *What), NumMismatched, 0);
	Test.TestTrue(FString::Printf(TEXT("%s: many boxes hold a part of the mesh"), *What), NumPartial > NumBoxes / 4);
}

#endif
