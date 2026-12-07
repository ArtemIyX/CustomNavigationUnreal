// Created by Stalker7274

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "PhysicsEngine/BodySetup.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Navigation/CustomNavigationGeometryProvider.h"
#include "Navigation/CustomNavigationStaticMeshGeometryProvider.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Navigation/Debug/CustomNavigationDebugActor.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CustomNavigationStaticMeshTests
{
constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
/** Polygons whose highest vertex is below this count as floor level [cm]. */
constexpr double FloorLevelMaxZ = 40.0;
constexpr double RegionHalfSize = 1100.0;
constexpr double RegionMinZ = -100.0;
constexpr double RegionMaxZ = 600.0;
constexpr int32 MaxSchedulerPasses = 8;
/** Distance within which two vertices count as the same point [cm]. */
constexpr double PointTolerance = 0.01;
/** Half size of the engine's basic shapes (100 cm cube, sphere and cylinder) [cm]. */
constexpr double ShapeHalfSize = 50.0;
/** Slack for tessellated round shapes and cooked collision [cm]. */
constexpr double ShapeTolerance = 1.0;
/** Lowest normal Z that counts as an upward face. */
constexpr double UpwardNormalMinZ = 0.99;
constexpr int32 BoxCorners = 8;
constexpr int32 BoxIndices = 36;
constexpr int32 FootprintCorners = 4;
const TCHAR* const CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
const TCHAR* const SpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
const TCHAR* const CylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");

/** True if a polygon whose vertices all lie within [MinZ, MaxZ] contains Point in XY. Polygons are CCW from +Z. */
bool IsCovered(const FCustomNavRegionMesh& Mesh, const FVector2D& Point, const double MinZ, const double MaxZ)
{
	for (int32 Poly = 0; Poly < Mesh.NumPolygons(); ++Poly)
	{
		const int32 Start = Mesh.PolyOffsets[Poly];
		const int32 Count = Mesh.NumPolygonVerts(Poly);
		bool bInside = true;
		for (int32 Index = 0; Index < Count && bInside; ++Index)
		{
			const FVector& A = Mesh.PolyVertices[Mesh.PolyIndices[Start + Index]];
			const FVector& B = Mesh.PolyVertices[Mesh.PolyIndices[Start + (Index + 1) % Count]];
			const bool bHeightOk = A.Z >= MinZ && A.Z <= MaxZ;
			const double Cross = (B.X - A.X) * (Point.Y - A.Y) - (B.Y - A.Y) * (Point.X - A.X);
			bInside = bHeightOk && Cross >= 0.0;
		}
		if (bInside)
		{
			return true;
		}
	}
	return false;
}

bool IsFloorWalkable(const FCustomNavRegionMesh& Mesh, const FVector2D& Point)
{
	return IsCovered(Mesh, Point, -FloorLevelMaxZ, FloorLevelMaxZ);
}

bool ContainsPoint(const TArray<FVector>& Points, const FVector& Expected)
{
	for (const FVector& Point : Points)
	{
		if (Point.Equals(Expected, PointTolerance))
		{
			return true;
		}
	}
	return false;
}

/** Every triangle of a closed convex shape faces away from Center. */
bool IsWoundOutward(const FCustomNavGeometryChunk& Chunk, const FVector& Center)
{
	for (int32 Index = 0; Index + 2 < Chunk.Indices.Num(); Index += 3)
	{
		const FVector& A = Chunk.Vertices[Chunk.Indices[Index]];
		const FVector& B = Chunk.Vertices[Chunk.Indices[Index + 1]];
		const FVector& C = Chunk.Vertices[Chunk.Indices[Index + 2]];
		const FVector Normal = FVector::CrossProduct(B - A, C - A);
		const FVector Centroid = (A + B + C) / 3.0;
		if (FVector::DotProduct(Normal, Centroid - Center) <= 0.0)
		{
			return false;
		}
	}
	return true;
}

/** True if some triangle at the top of the chunk faces straight up. */
bool HasUpwardTop(const FCustomNavGeometryChunk& Chunk, const double TopZ)
{
	for (int32 Index = 0; Index + 2 < Chunk.Indices.Num(); Index += 3)
	{
		const FVector& A = Chunk.Vertices[Chunk.Indices[Index]];
		const FVector& B = Chunk.Vertices[Chunk.Indices[Index + 1]];
		const FVector& C = Chunk.Vertices[Chunk.Indices[Index + 2]];
		const FVector Normal = FVector::CrossProduct(B - A, C - A).GetSafeNormal();
		if (Normal.Z >= UpwardNormalMinZ && FMath::IsNearlyEqual(A.Z, TopZ, ShapeTolerance))
		{
			return true;
		}
	}
	return false;
}

/** Test world with the subsystem in manual mode and one static mesh provider. */
struct FMeshEnv
{
	FTestWorldWrapper World;
	UCustomNavigationWorldSubsystem* Subsystem = nullptr;
	TSharedRef<TArray<TUniqueFunction<void()>>> Jobs = MakeShared<TArray<TUniqueFunction<void()>>>();
	TSharedRef<FCustomNavStaticMeshGeometryProvider> Provider = MakeShared<FCustomNavStaticMeshGeometryProvider>();
	FCustomNavRegionKey Key = FCustomNavRegionKey(TEXT("Meshes"), TEXT("Default"));

	bool Init(FAutomationTestBase& Test)
	{
		if (!World.CreateTestWorld(EWorldType::Game))
		{
			World.ForwardErrorMessages(&Test);
			return false;
		}
		Subsystem = UCustomNavigationWorldSubsystem::Get(World.GetTestWorld());
		if (!Test.TestNotNull(TEXT("Subsystem exists in a game world"), Subsystem))
		{
			return false;
		}
		TSharedRef<FCustomNavBuildExecutor, ESPMode::ThreadSafe> Executor =
			MakeShared<FCustomNavBuildExecutor, ESPMode::ThreadSafe>();
		Executor->LaunchWorker = [Jobs = Jobs](TUniqueFunction<void()>&& Work) {
			Jobs->Add(MoveTemp(Work));
		};
		Subsystem->SetAutoScheduleForTesting(false);
		Subsystem->SetBuildExecutorForTesting(Executor);
		Subsystem->SetClockForTesting([]() { return 0.0; });
		FCustomNavSchedulingPolicy Policy;
		Policy.DebounceSeconds = 0.0;
		Subsystem->SetSchedulingPolicy(Policy);
		Provider->SetReportsGeometryChanges(true);
		Subsystem->RegisterGeometryProvider(Provider);
		return true;
	}

	UStaticMeshComponent* SpawnMesh(UStaticMesh* Mesh, const FTransform& ComponentToWorld) const
	{
		AActor* Actor = World.GetTestWorld()->SpawnActor<AActor>();
		UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(Actor);
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetStaticMesh(Mesh);
		Component->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Actor->SetRootComponent(Component);
		Component->RegisterComponent();
		Component->SetWorldTransform(ComponentToWorld);
		return Component;
	}

	void RunJobs()
	{
		while (Jobs->Num() > 0)
		{
			TUniqueFunction<void()> Work = MoveTemp((*Jobs)[0]);
			Jobs->RemoveAt(0);
			Work();
		}
		Subsystem->ProcessCompletedBuilds();
	}

	FCustomNavRegionMeshPtr Rebuild()
	{
		TArray<FBox> DirtyBounds;
		Provider->GatherChanges(DirtyBounds);
		for (const FBox& Bounds : DirtyBounds)
		{
			Subsystem->InvalidateGeometry(Bounds);
		}
		return BuildUntilIdle();
	}

	FCustomNavRegionMeshPtr BuildUntilIdle()
	{
		for (int32 Pass = 0; Pass < MaxSchedulerPasses
							 && (Subsystem->NumPendingRegions() > 0 || Subsystem->IsBuildRunning() || Jobs->Num() > 0);
			++Pass)
		{
			Subsystem->FlushPendingBuilds();
			RunJobs();
		}
		return Subsystem->GetPublishedRegion(Key);
	}

	void RequestRegion()
	{
		FCustomNavRegionRequest Request;
		Request.Key = Key;
		Request.WorldBounds = FBox(
			FVector(-RegionHalfSize, -RegionHalfSize, RegionMinZ), FVector(RegionHalfSize, RegionHalfSize, RegionMaxZ));
		Subsystem->RequestRegionBuild(Request);
	}

	FString DescribeLastBuild() const { return Subsystem->GetRegionStatus(Key).LastDiagnostics.ToString(); }
};

FCustomNavGeometryRequest MakeWideRequest()
{
	constexpr double WideHalfSize = 5000.0;
	FCustomNavGeometryRequest Request;
	Request.WorldBounds = FBox(FVector(-WideHalfSize), FVector(WideHalfSize));
	return Request;
}

/** Collects one component through a fresh provider; returns its only chunk, or an empty one. */
FCustomNavGeometryChunk CollectComponent(UStaticMeshComponent* Component,
	const FCustomNavStaticMeshProviderFilter& Filter, FCustomNavDiagnostics& OutDiagnostics)
{
	FCustomNavStaticMeshGeometryProvider Provider;
	Provider.SetFilter(Filter);
	if (!Provider.RegisterComponent(Component))
	{
		return FCustomNavGeometryChunk();
	}
	FCustomNavGeometryCollector Collector(OutDiagnostics);
	if (Provider.CollectGeometry(MakeWideRequest(), Collector, OutDiagnostics) != ECustomNavCollectStatus::Success)
	{
		return FCustomNavGeometryChunk();
	}
	return Collector.GetChunks().Num() == 1 ? Collector.GetChunks()[0] : FCustomNavGeometryChunk();
}

FCustomNavGeometryChunk CollectComponent(UStaticMeshComponent* Component)
{
	FCustomNavDiagnostics Diagnostics;
	return CollectComponent(Component, FCustomNavStaticMeshProviderFilter(), Diagnostics);
}

/** Transient mesh whose body setup holds one simple box (100 cm) and, optionally, an unsupported tapered capsule. */
UStaticMesh* MakeTransientMesh(const bool bWithBox, const bool bWithTaperedCapsule)
{
	constexpr float BoxSize = 100.f;
	UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage());
	UBodySetup* BodySetup = NewObject<UBodySetup>(Mesh);
	if (bWithBox)
	{
		BodySetup->AggGeom.BoxElems.Add(FKBoxElem(BoxSize));
	}
	if (bWithTaperedCapsule)
	{
		BodySetup->AggGeom.TaperedCapsuleElems.Add(FKTaperedCapsuleElem());
	}
	Mesh->SetBodySetup(BodySetup);
	return Mesh;
}
}

// ---------------------------------------------------------------------------------------------------------------------
// Collision geometry: transform, winding, solid volumes, complex collision
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavStaticMeshGeometryTest, "CustomNavigation.StaticMeshes.Geometry", CustomNavigationStaticMeshTests::Flags)

bool FCustomNavStaticMeshGeometryTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationStaticMeshTests;
	FMeshEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, CubePath);
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, SpherePath);
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, CylinderPath);
	if (!TestNotNull(TEXT("Cube loads"), Cube) || !TestNotNull(TEXT("Sphere loads"), Sphere)
		|| !TestNotNull(TEXT("Cylinder loads"), Cylinder))
	{
		return false;
	}
	const FVector Half(ShapeHalfSize);

	// Rotated and non-uniformly scaled cube: its simple box, every corner transformed, faces outward.
	{
		const FTransform ToWorld(FRotator(0.0, 30.0, 20.0), FVector(100.0, 200.0, 300.0), FVector(2.0, 0.5, 1.5));
		const FCustomNavGeometryChunk Chunk = CollectComponent(Env.SpawnMesh(Cube, ToWorld));
		TestEqual(TEXT("Box collision: 8 corners"), Chunk.Vertices.Num(), BoxCorners);
		TestEqual(TEXT("Box collision: 12 triangles"), Chunk.Indices.Num(), BoxIndices);
		for (int32 Corner = 0; Corner < BoxCorners; ++Corner)
		{
			const FVector Local(
				(Corner & 1) ? Half.X : -Half.X, (Corner & 2) ? Half.Y : -Half.Y, (Corner & 4) ? Half.Z : -Half.Z);
			const FVector Expected = ToWorld.TransformPosition(Local);
			TestTrue(FString::Printf(TEXT("Corner %d at %s"), Corner, *Expected.ToString()),
				ContainsPoint(Chunk.Vertices, Expected));
		}
		TestTrue(TEXT("Rotated cube wound outward"), IsWoundOutward(Chunk, ToWorld.GetLocation()));
		TestEqual(TEXT("Rotated cube has a solid volume"), Chunk.SolidVolumes.Num(), 1);
	}

	// Mirroring scale keeps outward winding.
	{
		const FTransform ToWorld(FRotator(0.0, 10.0, 0.0), FVector::ZeroVector, FVector(-1.0, 2.0, 1.0));
		TestTrue(TEXT("Mirrored cube wound outward"),
			IsWoundOutward(CollectComponent(Env.SpawnMesh(Cube, ToWorld)), FVector::ZeroVector));
	}

	// Upright, scaled cube: the solid volume spans the scaled height under a footprint of the scaled square.
	{
		const FTransform ToWorld(FRotator(0.0, 45.0, 0.0), FVector(0.0, 0.0, 100.0), FVector(1.0, 1.0, 2.0));
		const FCustomNavGeometryChunk Chunk = CollectComponent(Env.SpawnMesh(Cube, ToWorld));
		if (TestEqual(TEXT("Upright cube has a solid volume"), Chunk.SolidVolumes.Num(), 1))
		{
			const FCustomNavSolidVolume& Volume = Chunk.SolidVolumes[0];
			TestEqual(TEXT("Volume bottom"), Volume.MinZ, 0.0, PointTolerance);
			TestEqual(TEXT("Volume top"), Volume.MaxZ, 200.0, PointTolerance);
			TestEqual(TEXT("Footprint has 4 points"), Volume.Footprint.Num(), FootprintCorners);
		}
	}

	// Sphere and cylinder: closed, outward, every vertex within the scaled shape.
	for (UStaticMesh* Round : {Sphere, Cylinder})
	{
		const FTransform ToWorld(FRotator(15.0, 0.0, 0.0), FVector(-300.0, 0.0, 100.0), FVector(2.0));
		const FCustomNavGeometryChunk Chunk = CollectComponent(Env.SpawnMesh(Round, ToWorld));
		const FString Name = Round->GetName();
		if (!TestTrue(FString::Printf(TEXT("%s collision collected"), *Name), Chunk.Indices.Num() > 0))
		{
			continue;
		}
		TestTrue(FString::Printf(TEXT("%s wound outward"), *Name), IsWoundOutward(Chunk, ToWorld.GetLocation()));
		TestEqual(FString::Printf(TEXT("%s has one solid volume"), *Name), Chunk.SolidVolumes.Num(), 1);
		const FBox Expected = Round->GetBoundingBox().TransformBy(ToWorld).ExpandBy(ShapeTolerance);
		bool bAllInside = true;
		for (const FVector& Vertex : Chunk.Vertices)
		{
			bAllInside = bAllInside && Expected.IsInsideOrOn(Vertex);
		}
		TestTrue(FString::Printf(TEXT("%s vertices within its bounds"), *Name), bAllInside);
	}

	// Complex collision: the cooked triangles, transformed, with the top facing +Z and no solid volume.
	{
		const FTransform ToWorld(FRotator::ZeroRotator, FVector(500.0, 0.0, 100.0), FVector(3.0, 1.0, 0.5));
		FCustomNavStaticMeshProviderFilter Filter;
		Filter.CollisionSource = ECustomNavMeshCollisionSource::ComplexOnly;
		FCustomNavDiagnostics Diagnostics;
		const FCustomNavGeometryChunk Chunk = CollectComponent(Env.SpawnMesh(Cube, ToWorld), Filter, Diagnostics);
		if (TestTrue(FString::Printf(TEXT("Complex collision collected\n%s"), *Diagnostics.ToString()),
				Chunk.Indices.Num() > 0))
		{
			TestEqual(TEXT("Complex collision has no solid volume"), Chunk.SolidVolumes.Num(), 0);
			TestTrue(TEXT("Complex top faces up at the scaled height"),
				HasUpwardTop(Chunk, ToWorld.GetLocation().Z + ShapeHalfSize * ToWorld.GetScale3D().Z));
			TestTrue(TEXT("Complex collision wound outward"), IsWoundOutward(Chunk, ToWorld.GetLocation()));
		}
	}

	// Mirrored complex collision is rewound.
	{
		const FTransform ToWorld(FRotator::ZeroRotator, FVector(0.0, 500.0, 100.0), FVector(1.0, -1.0, 1.0));
		FCustomNavStaticMeshProviderFilter Filter;
		Filter.CollisionSource = ECustomNavMeshCollisionSource::ComplexOnly;
		FCustomNavDiagnostics Diagnostics;
		const FCustomNavGeometryChunk Chunk = CollectComponent(Env.SpawnMesh(Cube, ToWorld), Filter, Diagnostics);
		TestTrue(TEXT("Mirrored complex collision wound outward"),
			Chunk.Indices.Num() > 0 && IsWoundOutward(Chunk, ToWorld.GetLocation()));
	}

	// Obstacle-only cube: every triangle carries the null area, the volume reaches the top.
	{
		const FTransform ToWorld(FVector(0.0, -500.0, 50.0));
		FCustomNavStaticMeshProviderFilter Filter;
		Filter.Area = CustomNavigation::Area::Null;
		FCustomNavDiagnostics Diagnostics;
		const FCustomNavGeometryChunk Chunk = CollectComponent(Env.SpawnMesh(Cube, ToWorld), Filter, Diagnostics);
		TestEqual(TEXT("One area per triangle"), Chunk.TriangleAreas.Num(), Chunk.Indices.Num() / 3);
		TestFalse(TEXT("Every triangle obstacle-only"), Chunk.TriangleAreas.Contains(CustomNavigation::Area::Walkable));
		if (TestEqual(TEXT("Obstacle-only cube has a volume"), Chunk.SolidVolumes.Num(), 1))
		{
			TestTrue(TEXT("Obstacle-only volume has a solid top"), Chunk.SolidVolumes[0].bSolidTop);
			TestEqual(TEXT("Obstacle-only volume reaches the top"), Chunk.SolidVolumes[0].MaxZ, 100.0, PointTolerance);
		}
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Provider: registration, change reports, filtering, missing and unsupported collision, destroyed components
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavStaticMeshProviderTest, "CustomNavigation.StaticMeshes.Provider", CustomNavigationStaticMeshTests::Flags)

bool FCustomNavStaticMeshProviderTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationStaticMeshTests;
	FMeshEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, CubePath);
	if (!TestNotNull(TEXT("Cube loads"), Cube))
	{
		return false;
	}
	const FCustomNavGeometryRequest Request = MakeWideRequest();
	FCustomNavStaticMeshGeometryProvider& Provider = *Env.Provider;

	UStaticMeshComponent* Component = Env.SpawnMesh(Cube, FTransform(FVector(0.0, 0.0, 50.0)));
	TestFalse(TEXT("nullptr is rejected"), Provider.RegisterComponent(nullptr));
	TestTrue(TEXT("Component registers"), Provider.RegisterComponent(Component));
	TestFalse(TEXT("Second registration is rejected"), Provider.RegisterComponent(Component));

	TArray<FBox> Dirty;
	TestEqual(TEXT("New component reports its bounds"), Provider.GatherChanges(Dirty), 1);
	TestTrue(TEXT("Reported bounds"),
		Dirty.Num() == 1 && Dirty[0].Equals(FBox(FVector(-50.0, -50.0, 0.0), FVector(50.0, 50.0, 100.0)), 0.01));
	Dirty.Reset();
	TestEqual(TEXT("Unchanged component reports nothing"), Provider.GatherChanges(Dirty), 0);

	Component->SetWorldLocation(FVector(300.0, 0.0, 50.0));
	TestEqual(TEXT("Moved component reports old and new bounds"), Provider.GatherChanges(Dirty), 2);
	Dirty.Reset();
	Component->SetWorldRotation(FRotator(0.0, 30.0, 0.0));
	TestEqual(TEXT("Rotated component reports old and new bounds"), Provider.GatherChanges(Dirty), 2);
	Dirty.Reset();
	Component->SetWorldScale3D(FVector(2.0, 1.0, 1.0));
	TestEqual(TEXT("Scaled component reports old and new bounds"), Provider.GatherChanges(Dirty), 2);
	Dirty.Reset();

	// Filtering
	{
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		Provider.CollectGeometry(Request, Collector, Diagnostics);
		TestEqual(TEXT("Component without collision is skipped"), Collector.GetChunks().Num(), 0);
		TestEqual(TEXT("Filtered component reports its last bounds"), Provider.GatherChanges(Dirty), 1);
		Dirty.Reset();
		Component->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Provider.GatherChanges(Dirty);
		Dirty.Reset();
	}

	// A new mesh is a change.
	{
		Component->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, SpherePath));
		TestEqual(TEXT("Changed mesh reports old and new bounds"), Provider.GatherChanges(Dirty), 2);
		Dirty.Reset();
		Component->SetStaticMesh(Cube);
		Provider.GatherChanges(Dirty);
		Dirty.Reset();
	}

	// Out of the requested bounds
	{
		FCustomNavGeometryRequest FarRequest;
		FarRequest.WorldBounds = FBox(FVector(5000.0), FVector(6000.0));
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		Provider.CollectGeometry(FarRequest, Collector, Diagnostics);
		TestEqual(TEXT("Component outside the request is skipped"), Collector.GetChunks().Num(), 0);
	}

	// No mesh: a warning, no geometry, the collection still succeeds.
	{
		UStaticMeshComponent* Empty = Env.SpawnMesh(nullptr, FTransform::Identity);
		FCustomNavStaticMeshGeometryProvider Local;
		TestTrue(TEXT("Component without mesh registers"), Local.RegisterComponent(Empty));
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		TestEqual(TEXT("Component without mesh collects"), Local.CollectGeometry(Request, Collector, Diagnostics),
			ECustomNavCollectStatus::Success);
		TestEqual(TEXT("Component without mesh adds nothing"), Collector.GetChunks().Num(), 0);
		TestTrue(
			TEXT("Missing collision reported"), Diagnostics.Contains(ECustomNavDiagnosticCode::CollisionUnavailable));
	}

	// A mesh whose body setup is empty, and one with an unsupported element next to a supported box.
	{
		FCustomNavDiagnostics Diagnostics;
		const FCustomNavGeometryChunk Missing =
			CollectComponent(Env.SpawnMesh(MakeTransientMesh(false, false), FTransform::Identity),
				FCustomNavStaticMeshProviderFilter(), Diagnostics);
		TestEqual(TEXT("Empty body setup adds nothing"), Missing.Indices.Num(), 0);
		TestTrue(
			TEXT("Empty body setup reported"), Diagnostics.Contains(ECustomNavDiagnosticCode::CollisionUnavailable));

		FCustomNavDiagnostics UnsupportedDiagnostics;
		const FCustomNavGeometryChunk Partial =
			CollectComponent(Env.SpawnMesh(MakeTransientMesh(true, true), FTransform::Identity),
				FCustomNavStaticMeshProviderFilter(), UnsupportedDiagnostics);
		TestEqual(TEXT("Supported box still collected"), Partial.Indices.Num(), BoxIndices);
		TestTrue(TEXT("Unsupported element reported"),
			UnsupportedDiagnostics.Contains(ECustomNavDiagnosticCode::UnsupportedCollision));
	}

	// Instanced components are refused; actor registration skips them.
	{
		AActor* Actor = Env.World.GetTestWorld()->SpawnActor<AActor>();
		UInstancedStaticMeshComponent* Instanced = NewObject<UInstancedStaticMeshComponent>(Actor);
		Actor->SetRootComponent(Instanced);
		Instanced->RegisterComponent();
		TestFalse(TEXT("Instanced component is refused"), Provider.RegisterComponent(Instanced));
		TestEqual(TEXT("Actor registration skips instanced components"), Provider.RegisterActor(Actor), 0);
	}

	// Two providers with the shared default domain see the same component: it is collected once.
	{
		FCustomNavStaticMeshGeometryProvider First;
		FCustomNavStaticMeshGeometryProvider Second;
		TestTrue(TEXT("First provider registers"), First.RegisterComponent(Component));
		TestTrue(TEXT("Second provider registers"), Second.RegisterComponent(Component));
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		First.CollectGeometry(Request, Collector, Diagnostics);
		Second.CollectGeometry(Request, Collector, Diagnostics);
		TestEqual(TEXT("Shared component collected once"), Collector.GetChunks().Num(), 1);
	}

	// Unregistered from the world, then destroyed: skipped safely, reported once, forgotten.
	{
		Component->UnregisterComponent();
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		TestEqual(TEXT("Unregistered component collects"), Provider.CollectGeometry(Request, Collector, Diagnostics),
			ECustomNavCollectStatus::Success);
		TestEqual(TEXT("Unregistered component skipped"), Collector.GetChunks().Num(), 0);
		Component->RegisterComponent();
		Component->DestroyComponent();
		FCustomNavGeometryCollector AfterDestroy(Diagnostics);
		TestEqual(TEXT("Destroyed component collects"), Provider.CollectGeometry(Request, AfterDestroy, Diagnostics),
			ECustomNavCollectStatus::Success);
		TestEqual(TEXT("Destroyed component skipped"), AfterDestroy.GetChunks().Num(), 0);
		TestEqual(TEXT("Bounds from before leaving the world reported once"), Provider.GatherChanges(Dirty), 1);
		TestEqual(TEXT("Destroyed component forgotten"), Provider.NumComponents(), 0);
		Dirty.Reset();
	}

	// Actor registration and unregistration
	{
		UStaticMeshComponent* Other = Env.SpawnMesh(Cube, FTransform::Identity);
		TestEqual(TEXT("Actor registers its component"), Provider.RegisterActor(Other->GetOwner()), 1);
		Provider.GatherChanges(Dirty);
		Dirty.Reset();
		TestEqual(TEXT("nullptr actor unregisters nothing"), Provider.UnregisterActor(nullptr), 0);
		TestEqual(TEXT("Actor unregisters its component"), Provider.UnregisterActor(Other->GetOwner()), 1);
		TestEqual(TEXT("Unregistered component reports its last bounds"), Provider.GatherChanges(Dirty), 1);
		Dirty.Reset();
	}

	// World origin shift is not reported as a change of every component.
	{
		const FVector Offset(1000.0, -500.0, 0.0);
		UStaticMeshComponent* Shifted = Env.SpawnMesh(Cube, FTransform(FVector(0.0, 0.0, 50.0)));
		TestTrue(TEXT("Shifted component registers"), Provider.RegisterComponent(Shifted));
		Provider.GatherChanges(Dirty);
		Dirty.Reset();
		Shifted->SetWorldLocation(Shifted->GetComponentLocation() + Offset);
		Provider.ApplyWorldOriginShift(Offset);
		TestEqual(TEXT("Origin shift reports no change"), Provider.GatherChanges(Dirty), 0);
		Provider.Clear();
		TestEqual(TEXT("Clear removes every component"), Provider.NumComponents(), 0);
		TestEqual(TEXT("Cleared component reports its last bounds"), Provider.GatherChanges(Dirty), 1);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Smoke test: floor and several static meshes through the real build pipeline (manual executor)
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavStaticMeshSmokeTest, "CustomNavigation.StaticMeshes.Smoke", CustomNavigationStaticMeshTests::Flags)

bool FCustomNavStaticMeshSmokeTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationStaticMeshTests;
	FMeshEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, CubePath);
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, CylinderPath);
	if (!TestNotNull(TEXT("Cube loads"), Cube) || !TestNotNull(TEXT("Cylinder loads"), Cylinder))
	{
		return false;
	}
	const FCustomNavBuildSettings Settings;
	constexpr double ClearSlack = 60.0;
	// Floor top at Z = 0 (20 m cube scaled flat), a tall cube turned by 45 degrees, a low cube scaled along Y, a pillar.
	UStaticMeshComponent* Floor =
		Env.SpawnMesh(Cube, FTransform(FRotator::ZeroRotator, FVector(0.0, 0.0, -10.0), FVector(20.0, 20.0, 0.2)));
	UStaticMeshComponent* Obstacle =
		Env.SpawnMesh(Cube, FTransform(FRotator(0.0, 45.0, 0.0), FVector(0.0, 0.0, 150.0), FVector(4.0, 4.0, 3.0)));
	UStaticMeshComponent* Platform =
		Env.SpawnMesh(Cube, FTransform(FRotator::ZeroRotator, FVector(600.0, 0.0, 40.0), FVector(2.0, 6.0, 0.8)));
	const FVector2D PillarCenter(-600.0, 600.0);
	UStaticMeshComponent* Pillar = Env.SpawnMesh(
		Cylinder, FTransform(FRotator::ZeroRotator, FVector(PillarCenter, 150.0), FVector(2.0, 2.0, 3.0)));
	TestEqual(TEXT("Floor actor registers"), Env.Provider->RegisterActor(Floor->GetOwner()), 1);
	TestTrue(TEXT("Obstacle registers"), Env.Provider->RegisterComponent(Obstacle));
	TestTrue(TEXT("Platform registers"), Env.Provider->RegisterComponent(Platform));
	TestTrue(TEXT("Pillar registers"), Env.Provider->RegisterComponent(Pillar));
	Env.RequestRegion();
	FCustomNavRegionMeshPtr Mesh = Env.Rebuild();
	if (!TestTrue(FString::Printf(TEXT("Static meshes build\n%s"), *Env.DescribeLastBuild()), Mesh.IsValid()))
	{
		return false;
	}

	const double Clear = 200.0 * UE_DOUBLE_SQRT_2 + Settings.AgentRadius + ClearSlack;
	TestFalse(TEXT("No floor navmesh inside the rotated obstacle"), IsFloorWalkable(*Mesh, FVector2D(0.0, 0.0)));
	TestFalse(TEXT("No floor navmesh inside the obstacle (off centre)"), IsFloorWalkable(*Mesh, FVector2D(120.0, 0.0)));
	TestTrue(TEXT("Obstacle top is walkable"), IsCovered(*Mesh, FVector2D(0.0, 0.0), 250.0, 350.0));
	TestTrue(TEXT("Floor walkable at -X of the obstacle"), IsFloorWalkable(*Mesh, FVector2D(-Clear, 0.0)));
	TestTrue(TEXT("Floor walkable at +Y of the obstacle"), IsFloorWalkable(*Mesh, FVector2D(0.0, Clear)));
	TestTrue(TEXT("Floor walkable at -Y of the obstacle"), IsFloorWalkable(*Mesh, FVector2D(0.0, -Clear)));

	TestFalse(TEXT("No floor navmesh under the scaled platform"), IsFloorWalkable(*Mesh, FVector2D(600.0, 100.0)));
	TestTrue(TEXT("Scaled platform top is walkable"), IsCovered(*Mesh, FVector2D(600.0, 0.0), 60.0, 100.0));
	TestTrue(TEXT("Floor walkable beyond the scaled side"),
		IsFloorWalkable(*Mesh, FVector2D(600.0, 300.0 + Settings.AgentRadius + ClearSlack)));

	TestFalse(TEXT("No floor navmesh inside the pillar"), IsFloorWalkable(*Mesh, PillarCenter));
	TestTrue(TEXT("Floor walkable beside the pillar"),
		IsFloorWalkable(*Mesh, PillarCenter + FVector2D(100.0 + Settings.AgentRadius + ClearSlack, 0.0)));

	// Move, then rotate and scale the obstacle: the old place opens up, the new one is blocked.
	Obstacle->SetWorldLocation(FVector(-500.0, -500.0, 150.0));
	Mesh = Env.Rebuild();
	if (TestTrue(TEXT("Moved obstacle builds"), Mesh.IsValid()))
	{
		TestTrue(TEXT("Old obstacle place walkable"), IsFloorWalkable(*Mesh, FVector2D(0.0, 0.0)));
		TestFalse(TEXT("New obstacle place blocked"), IsFloorWalkable(*Mesh, FVector2D(-500.0, -500.0)));
	}
	const FVector2D AlongX(-500.0 + 320.0, -500.0);
	Obstacle->SetWorldRotation(FRotator::ZeroRotator);
	Obstacle->SetWorldScale3D(FVector(8.0, 2.0, 3.0));
	Mesh = Env.Rebuild();
	if (TestTrue(TEXT("Rotated and scaled obstacle builds"), Mesh.IsValid()))
	{
		TestFalse(TEXT("Stretched obstacle blocks along X"), IsFloorWalkable(*Mesh, AlongX));
		TestTrue(TEXT("Narrowed obstacle frees Y"),
			IsFloorWalkable(*Mesh, FVector2D(-500.0, -500.0 + 100.0 + Settings.AgentRadius + ClearSlack)));
	}

	// Remove the obstacle, destroy the platform's actor: both places are plain floor again.
	Env.Provider->UnregisterComponent(Obstacle);
	Platform->GetOwner()->Destroy();
	Mesh = Env.Rebuild();
	if (TestTrue(TEXT("Build after removal"), Mesh.IsValid()))
	{
		TestTrue(TEXT("Removed obstacle place walkable"), IsFloorWalkable(*Mesh, FVector2D(-500.0, -500.0)));
		TestTrue(TEXT("Destroyed platform place walkable"), IsFloorWalkable(*Mesh, FVector2D(600.0, 100.0)));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Debug actor: mesh sources add and release a provider and their collision reaches the drawn navmesh
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavStaticMeshDebugActorTest, "CustomNavigation.StaticMeshes.DebugActor",
	CustomNavigationStaticMeshTests::Flags)

bool FCustomNavStaticMeshDebugActorTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationStaticMeshTests;
	FMeshEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, CubePath);
	if (!TestNotNull(TEXT("Cube loads"), Cube))
	{
		return false;
	}
	const int32 ProvidersBefore = Env.Subsystem->NumGeometryProviders();
	ACustomNavigationDebugActor* Actor = Env.World.GetTestWorld()->SpawnActorDeferred<ACustomNavigationDebugActor>(
		ACustomNavigationDebugActor::StaticClass(), FTransform::Identity);
	if (!TestNotNull(TEXT("Debug actor spawns"), Actor))
	{
		return false;
	}
	Actor->bUseHardcodedTestScene = false;
	Actor->bAutoDetectBoxChanges = false;
	Actor->bBuildOnBeginPlay = false;
	Actor->bAutoRebuildInEditor = false;
	Actor->FinishSpawning(FTransform::Identity);

	UStaticMeshComponent* Floor =
		Env.SpawnMesh(Cube, FTransform(FRotator::ZeroRotator, FVector(0.0, 0.0, -10.0), FVector(20.0, 20.0, 0.2)));
	UStaticMeshComponent* Obstacle =
		Env.SpawnMesh(Cube, FTransform(FRotator::ZeroRotator, FVector(0.0, 0.0, 150.0), FVector(4.0, 4.0, 3.0)));
	Actor->RegisterMeshActor(Floor->GetOwner());
	TestEqual(TEXT("A mesh actor adds the debug actor's provider"), Env.Subsystem->NumGeometryProviders(),
		ProvidersBefore + 1);
	Actor->RegisterMeshComponent(Obstacle);
	TestEqual(TEXT("A second mesh shares the provider"), Env.Subsystem->NumGeometryProviders(), ProvidersBefore + 1);

	Env.Key = Actor->GetRegionKey();
	const FCustomNavRegionMeshPtr Mesh = Env.BuildUntilIdle();
	if (TestTrue(FString::Printf(TEXT("Debug actor region builds\n%s"), *Env.DescribeLastBuild()), Mesh.IsValid()))
	{
		TestTrue(TEXT("Floor walkable away from the obstacle"), IsFloorWalkable(*Mesh, FVector2D(0.0, 500.0)));
		TestFalse(TEXT("Floor blocked under the obstacle"), IsFloorWalkable(*Mesh, FVector2D(0.0, 0.0)));
	}

	Actor->UnregisterMeshComponent(Obstacle);
	Actor->UnregisterMeshActor(Floor->GetOwner());
	TestEqual(TEXT("The last mesh gone releases the provider"), Env.Subsystem->NumGeometryProviders(), ProvidersBefore);
	Actor->Destroy();
	return true;
}

#endif
