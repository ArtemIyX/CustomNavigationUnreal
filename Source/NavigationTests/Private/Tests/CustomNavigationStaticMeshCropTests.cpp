// Created by Stalker7274

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Navigation/CustomNavigationGeometryProvider.h"
#include "Navigation/CustomNavigationStaticMeshGeometryProvider.h"
#include "Navigation/CustomNavigationTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CustomNavigationStaticMeshCropTests
{
constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
const TCHAR* const CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
/** The engine cube splits every face into 2 x 2 quads: 6 faces x 8 triangles. */
constexpr int32 CubeMeshIndices = 144;
constexpr int32 TriangleIndices = 3;
/** The 100 cm cube scaled to a 2000 x 2000 x 10 cm floor slab around the origin. */
const FVector FloorScale(20.0, 20.0, 0.1);
/** A small region inside one quarter of the slab, away from its edges and centre lines. */
const FBox CornerBounds(FVector(500.0, 500.0, -50.0), FVector(900.0, 900.0, 50.0));
const FBox WholeBounds(FVector(-5000.0), FVector(5000.0));

/** Collects the component once through the provider; returns its only chunk, or an empty one. */
FCustomNavGeometryChunk Collect(FCustomNavStaticMeshGeometryProvider& Provider, const FBox& KeepBounds)
{
	FCustomNavGeometryRequest Request;
	Request.WorldBounds = WholeBounds;
	Request.KeepBounds = KeepBounds;
	FCustomNavDiagnostics Diagnostics;
	FCustomNavGeometryCollector Collector(Diagnostics);
	if (Provider.CollectGeometry(Request, Collector, Diagnostics) != ECustomNavCollectStatus::Success)
	{
		return FCustomNavGeometryChunk();
	}
	return Collector.GetChunks().Num() == 1 ? Collector.GetChunks()[0] : FCustomNavGeometryChunk();
}

/** True when every triangle of the chunk touches Bounds. */
bool AllTrianglesTouch(const FCustomNavGeometryChunk& Chunk, const FBox& Bounds)
{
	for (int32 First = 0; First + TriangleIndices <= Chunk.Indices.Num(); First += TriangleIndices)
	{
		FBox Triangle(ForceInit);
		for (int32 Corner = 0; Corner < TriangleIndices; ++Corner)
		{
			Triangle += Chunk.Vertices[Chunk.Indices[First + Corner]];
		}
		if (!Triangle.Intersect(Bounds))
		{
			return false;
		}
	}
	return true;
}
}

// ---------------------------------------------------------------------------------------------------------------------
// KeepBounds: a large mesh sends a small region only the triangles and solids near it, with their areas.
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavStaticMeshCropTest, "CustomNavigation.StaticMeshes.CropToRegion",
	CustomNavigationStaticMeshCropTests::Flags)

bool FCustomNavStaticMeshCropTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationStaticMeshCropTests;
	FTestWorldWrapper World;
	if (!World.CreateTestWorld(EWorldType::Game))
	{
		World.ForwardErrorMessages(this);
		return false;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, CubePath);
	if (!TestNotNull(TEXT("Cube loads"), Cube))
	{
		return false;
	}
	AActor* Actor = World.GetTestWorld()->SpawnActor<AActor>();
	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(Actor);
	Component->SetStaticMesh(Cube);
	Component->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Actor->SetRootComponent(Component);
	Component->RegisterComponent();
	Component->SetWorldTransform(FTransform(FQuat::Identity, FVector::ZeroVector, FloorScale));

	FCustomNavStaticMeshGeometryProvider Provider;
	FCustomNavStaticMeshProviderFilter Filter;
	// Obstacle-only: per-triangle areas and a solid volume, both of which must follow the kept triangles.
	Filter.Area = CustomNavigation::Area::Null;
	Provider.SetFilter(Filter);
	if (!TestTrue(TEXT("Floor registers"), Provider.RegisterComponent(Component)))
	{
		return false;
	}

	const FCustomNavGeometryChunk Full = Collect(Provider, FBox(ForceInit));
	TestEqual(TEXT("Unknown keep bounds: whole mesh"), Full.Indices.Num(), CubeMeshIndices);
	const FCustomNavGeometryChunk Inside = Collect(Provider, WholeBounds);
	TestEqual(TEXT("Mesh inside the keep bounds: whole mesh"), Inside.Indices.Num(), CubeMeshIndices);

	const FCustomNavGeometryChunk Cropped = Collect(Provider, CornerBounds);
	TestTrue(TEXT("Small region gets some triangles"), Cropped.Indices.Num() > 0);
	TestTrue(TEXT("Small region gets a quarter of the slab at most"), Cropped.Indices.Num() <= CubeMeshIndices / 4);
	TestTrue(TEXT("Kept triangles touch the region"), AllTrianglesTouch(Cropped, CornerBounds));
	TestTrue(TEXT("Only used vertices are copied"), Cropped.Vertices.Num() <= Cropped.Indices.Num());
	TestEqual(TEXT("One area per kept triangle"), Cropped.TriangleAreas.Num(), Cropped.Indices.Num() / TriangleIndices);
	TestEqual(TEXT("Solid volume over the region is kept"), Cropped.SolidVolumes.Num(), Full.SolidVolumes.Num());

	const FBox FarBounds(FVector(3000.0), FVector(3500.0));
	TestEqual(TEXT("Nothing near the keep bounds: no chunk"), Collect(Provider, FarBounds).Indices.Num(), 0);
	return true;
}

#endif
