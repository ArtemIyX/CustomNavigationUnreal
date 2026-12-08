// Created by Stalker7274

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
// The Chaos shape headers behind this include call accessors deprecated in UE 5.6.
PRAGMA_DISABLE_DEPRECATION_WARNINGS
#include "PhysicsEngine/BodySetup.h"
PRAGMA_ENABLE_DEPRECATION_WARNINGS
#include "UObject/Package.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Navigation/CustomNavigationGeometryProvider.h"
#include "Navigation/CustomNavigationChaosStaticMeshProvider.h"
#include "Navigation/CustomNavigationStaticMeshGeometryProvider.h"
#include "Navigation/CustomNavigationStaticMeshProviderFilter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CustomNavigationChaosDedupTests
{
constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
constexpr double WorldHalfSize = 5000.0;
const TCHAR* const CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");

/** What one collector holds after two providers collected the same component. */
struct FPairResult
{
	int32 NumChunks = 0;
	uint8 bHasConflict : 1 = false;
	uint8 bHasDuplicate : 1 = false;
	FCustomNavSourceKey FirstKey;
};

FCustomNavStaticMeshProviderFilter MakeFilter(const ECustomNavMeshCollisionSource CollisionSource, const uint8 Area)
{
	FCustomNavStaticMeshProviderFilter Filter;
	Filter.CollisionSource = CollisionSource;
	Filter.Area = Area;
	return Filter;
}

UStaticMeshComponent* SpawnMesh(UWorld& World, UStaticMesh* Mesh)
{
	AActor* Actor = World.SpawnActor<AActor>();
	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(Actor);
	Component->SetStaticMesh(Mesh);
	Actor->SetRootComponent(Component);
	Component->RegisterComponent();
	return Component;
}

/** Registers Component with both providers and collects them, First then Second, into one collector. */
FPairResult CollectPair(
	FCustomNavStaticMeshProviderBase& First, FCustomNavStaticMeshProviderBase& Second, UStaticMeshComponent* Component)
{
	FPairResult Result;
	if (!First.RegisterComponent(Component) || !Second.RegisterComponent(Component))
	{
		return Result;
	}
	FCustomNavGeometryRequest Request;
	Request.WorldBounds = FBox(FVector(-WorldHalfSize), FVector(WorldHalfSize));
	FCustomNavDiagnostics Diagnostics;
	FCustomNavGeometryCollector Collector(Diagnostics);
	First.CollectGeometry(Request, Collector, Diagnostics);
	Second.CollectGeometry(Request, Collector, Diagnostics);
	Result.NumChunks = Collector.GetChunks().Num();
	Result.bHasConflict = Collector.HasConflict();
	Result.bHasDuplicate = Diagnostics.Contains(ECustomNavDiagnosticCode::DuplicateSourceSkipped);
	if (Result.NumChunks > 0)
	{
		Result.FirstKey = Collector.GetChunks()[0].Key;
	}
	return Result;
}

#if WITH_EDITORONLY_DATA
/** Mesh whose collision is the cube's complex triangles, with no simple shape. */
UStaticMesh* MakeComplexOnlyMesh(UStaticMesh* Cube)
{
	UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage());
	Mesh->SetBodySetup(NewObject<UBodySetup>(Mesh));
	Mesh->ComplexCollisionMesh = Cube;
	return Mesh;
}
#endif
}

// ---------------------------------------------------------------------------------------------------------------------
// The core and Chaos providers read the same complex triangles of one component: collected once. Simple shapes and a
// different filter keep their own chunks.
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavChaosCrossProviderDedupTest, "CustomNavigation.Chaos.CrossProviderDedup",
	CustomNavigationChaosDedupTests::Flags)

bool FCustomNavChaosCrossProviderDedupTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationChaosDedupTests;
	FTestWorldWrapper World;
	if (!World.CreateTestWorld(EWorldType::Game))
	{
		World.ForwardErrorMessages(this);
		return false;
	}
	UWorld& TestWorld = *World.GetTestWorld();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, CubePath);
	if (!TestNotNull(TEXT("Cube loads"), Cube))
	{
		return false;
	}
	constexpr uint8 Walkable = CustomNavigation::Area::Walkable;
	const FCustomNavStaticMeshProviderFilter ComplexOnly =
		MakeFilter(ECustomNavMeshCollisionSource::ComplexOnly, Walkable);

	// Same ComplexOnly filter in both backends: one chunk under the shared complex domain.
	{
		FCustomNavStaticMeshGeometryProvider Core;
		FCustomNavChaosStaticMeshProvider Chaos;
		Core.SetFilter(ComplexOnly);
		Chaos.SetFilter(ComplexOnly);
		const FPairResult Result = CollectPair(Core, Chaos, SpawnMesh(TestWorld, Cube));
		TestEqual(TEXT("ComplexOnly in both backends: one chunk"), Result.NumChunks, 1);
		TestFalse(TEXT("ComplexOnly in both backends: no conflict"), static_cast<bool>(Result.bHasConflict));
		TestTrue(TEXT("ComplexOnly in both backends: duplicate reported"), static_cast<bool>(Result.bHasDuplicate));
		TestEqual(TEXT("ComplexOnly chunk uses the shared complex domain"), Result.FirstKey.Domain,
			FCustomNavStaticMeshProviderBase::GetComplexDomain());
	}

	// The core's Default reads the complex triangles too, so it matches the Chaos ComplexOnly output.
	{
		FCustomNavStaticMeshGeometryProvider Core;
		FCustomNavChaosStaticMeshProvider Chaos;
		Chaos.SetFilter(ComplexOnly);
		const FPairResult Result = CollectPair(Chaos, Core, SpawnMesh(TestWorld, Cube));
		TestEqual(TEXT("Core Default and Chaos ComplexOnly: one chunk"), Result.NumChunks, 1);
		TestFalse(TEXT("Core Default and Chaos ComplexOnly: no conflict"), static_cast<bool>(Result.bHasConflict));
	}

	// The Chaos Default reads the cube's simple box: different geometry, its own chunk.
	{
		FCustomNavStaticMeshGeometryProvider Core;
		FCustomNavChaosStaticMeshProvider Chaos;
		Core.SetFilter(ComplexOnly);
		const FPairResult Result = CollectPair(Core, Chaos, SpawnMesh(TestWorld, Cube));
		TestEqual(TEXT("Simple box next to complex triangles: two chunks"), Result.NumChunks, 2);
		TestFalse(TEXT("Simple box next to complex triangles: no conflict"), static_cast<bool>(Result.bHasConflict));
	}

	// A different area keeps a distinct key even for the same complex triangles.
	{
		FCustomNavStaticMeshGeometryProvider Core;
		FCustomNavChaosStaticMeshProvider Chaos;
		Core.SetFilter(ComplexOnly);
		Chaos.SetFilter(MakeFilter(ECustomNavMeshCollisionSource::ComplexOnly, CustomNavigation::Area::Null));
		const FPairResult Result = CollectPair(Core, Chaos, SpawnMesh(TestWorld, Cube));
		TestEqual(TEXT("Different areas: two chunks"), Result.NumChunks, 2);
		TestFalse(TEXT("Different areas: no conflict"), static_cast<bool>(Result.bHasConflict));
	}

#if WITH_EDITORONLY_DATA
	// No simple shape: the Chaos Default falls back to the same complex triangles the core Default reads.
	{
		FCustomNavStaticMeshGeometryProvider Core;
		FCustomNavChaosStaticMeshProvider Chaos;
		const FPairResult Result = CollectPair(Chaos, Core, SpawnMesh(TestWorld, MakeComplexOnlyMesh(Cube)));
		TestEqual(TEXT("Default complex fallback in both backends: one chunk"), Result.NumChunks, 1);
		TestFalse(
			TEXT("Default complex fallback in both backends: no conflict"), static_cast<bool>(Result.bHasConflict));
		TestTrue(TEXT("Default complex fallback in both backends: duplicate reported"),
			static_cast<bool>(Result.bHasDuplicate));
		TestEqual(TEXT("Default complex fallback uses the shared complex domain"), Result.FirstKey.Domain,
			FCustomNavStaticMeshProviderBase::GetComplexDomain());
	}
#endif
	return true;
}

#endif
