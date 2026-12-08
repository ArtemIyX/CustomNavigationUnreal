// Created by Stalker7274

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Components/InstancedStaticMeshComponent.h"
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
#include "Navigation/CustomNavigationMeshCollisionData.h"
#include "Navigation/CustomNavigationStaticMeshGeometryProvider.h"
#include "Navigation/CustomNavigationStaticMeshTriangleReader.h"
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
/** Slack for tessellated round shapes [cm]. */
constexpr double ShapeTolerance = 1.0;
/** Lowest normal Z that counts as an upward face. */
constexpr double UpwardNormalMinZ = 0.99;
constexpr int32 BoxCorners = 8;
/** The engine cube splits every face into 2 x 2 quads: 6 faces x 8 triangles. */
constexpr int32 CubeMeshIndices = 144;
constexpr int32 TriangleIndices = 3;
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

/** Makes the triangle reader take the cooked-build path while it lives. */
struct FSimulatedCookedBuild
{
	FSimulatedCookedBuild() { FCustomNavStaticMeshTriangleReader::SetSimulateCookedBuild(true); }
	~FSimulatedCookedBuild() { FCustomNavStaticMeshTriangleReader::SetSimulateCookedBuild(false); }
};

/**
 * Test world with the subsystem in manual mode, a walkable static mesh provider and an obstacle-only one. Complex
 * collision has no inside, so only obstacle-only meshes keep a floor that runs through them from being walkable.
 */
struct FMeshEnv
{
	FTestWorldWrapper World;
	UCustomNavigationWorldSubsystem* Subsystem = nullptr;
	TSharedRef<TArray<TUniqueFunction<void()>>> Jobs = MakeShared<TArray<TUniqueFunction<void()>>>();
	TSharedRef<FCustomNavStaticMeshGeometryProvider> Provider = MakeShared<FCustomNavStaticMeshGeometryProvider>();
	TSharedRef<FCustomNavStaticMeshGeometryProvider> Obstacles = MakeShared<FCustomNavStaticMeshGeometryProvider>();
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
		FCustomNavStaticMeshProviderFilter ObstacleFilter;
		ObstacleFilter.Area = CustomNavigation::Area::Null;
		Obstacles->SetFilter(ObstacleFilter);
		Provider->SetReportsGeometryChanges(true);
		Obstacles->SetReportsGeometryChanges(true);
		Subsystem->RegisterGeometryProvider(Provider);
		Subsystem->RegisterGeometryProvider(Obstacles);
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
		Obstacles->GatherChanges(DirtyBounds);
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

/** Transient mesh with an empty body setup and no render data, so it has no triangles of its own. */
UStaticMesh* MakeTransientMesh()
{
	UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage());
	Mesh->SetBodySetup(NewObject<UBodySetup>(Mesh));
	return Mesh;
}

/** One upward triangle baked into the mesh's Custom Navigation Collision Data. */
void AddBakedTriangle(UStaticMesh& Mesh)
{
	constexpr float Size = 100.f;
	UCustomNavMeshCollisionData* Data = NewObject<UCustomNavMeshCollisionData>(&Mesh);
	Data->Vertices = {FVector3f::ZeroVector, FVector3f(Size, 0.f, 0.f), FVector3f(0.f, Size, 0.f)};
	Data->Indices = {0, 1, 2};
	Mesh.AddAssetUserData(Data);
}
}

// ---------------------------------------------------------------------------------------------------------------------
// Complex collision geometry: transform, winding, obstacle areas, simple collision refused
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

	// Rotated and non-uniformly scaled cube: its complex triangles, every corner transformed, faces outward.
	{
		const FTransform ToWorld(FRotator(0.0, 30.0, 20.0), FVector(100.0, 200.0, 300.0), FVector(2.0, 0.5, 1.5));
		FCustomNavDiagnostics Diagnostics;
		const FCustomNavGeometryChunk Chunk =
			CollectComponent(Env.SpawnMesh(Cube, ToWorld), FCustomNavStaticMeshProviderFilter(), Diagnostics);
		TestEqual(FString::Printf(TEXT("Cube collision: 12 triangles\n%s"), *Diagnostics.ToString()),
			Chunk.Indices.Num(), CubeMeshIndices);
		for (int32 Corner = 0; Corner < BoxCorners; ++Corner)
		{
			const FVector Local(
				(Corner & 1) ? Half.X : -Half.X, (Corner & 2) ? Half.Y : -Half.Y, (Corner & 4) ? Half.Z : -Half.Z);
			const FVector Expected = ToWorld.TransformPosition(Local);
			TestTrue(FString::Printf(TEXT("Corner %d at %s"), Corner, *Expected.ToString()),
				ContainsPoint(Chunk.Vertices, Expected));
		}
		TestTrue(TEXT("Rotated cube wound outward"), IsWoundOutward(Chunk, ToWorld.GetLocation()));
		TestEqual(TEXT("Complex collision has no solid volume"), Chunk.SolidVolumes.Num(), 0);
	}

	// Scaled cube: the top faces +Z at the scaled height.
	{
		const FTransform ToWorld(FRotator::ZeroRotator, FVector(500.0, 0.0, 100.0), FVector(3.0, 1.0, 0.5));
		const FCustomNavGeometryChunk Chunk = CollectComponent(Env.SpawnMesh(Cube, ToWorld));
		TestTrue(TEXT("Top faces up at the scaled height"),
			HasUpwardTop(Chunk, ToWorld.GetLocation().Z + ShapeHalfSize * ToWorld.GetScale3D().Z));
	}

	// A mirroring scale is rewound.
	{
		const FTransform ToWorld(FRotator(0.0, 10.0, 0.0), FVector(0.0, 500.0, 100.0), FVector(-1.0, 2.0, 1.0));
		const FCustomNavGeometryChunk Chunk = CollectComponent(Env.SpawnMesh(Cube, ToWorld));
		TestTrue(TEXT("Mirrored cube wound outward"),
			Chunk.Indices.Num() > 0 && IsWoundOutward(Chunk, ToWorld.GetLocation()));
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
		const FBox Expected = Round->GetBoundingBox().TransformBy(ToWorld).ExpandBy(ShapeTolerance);
		bool bAllInside = true;
		for (const FVector& Vertex : Chunk.Vertices)
		{
			bAllInside = bAllInside && Expected.IsInsideOrOn(Vertex);
		}
		TestTrue(FString::Printf(TEXT("%s vertices within its bounds"), *Name), bAllInside);
	}

	// Obstacle-only cube: every triangle carries the null area. The authored triangles alone mark it: a hull prism
	// would also block the clear opening of an arch or any other concave mesh.
	{
		const FTransform ToWorld(FVector(0.0, -500.0, 50.0));
		FCustomNavStaticMeshProviderFilter Filter;
		Filter.Area = CustomNavigation::Area::Null;
		FCustomNavDiagnostics Diagnostics;
		const FCustomNavGeometryChunk Chunk = CollectComponent(Env.SpawnMesh(Cube, ToWorld), Filter, Diagnostics);
		TestEqual(TEXT("One area per triangle"), Chunk.TriangleAreas.Num(), Chunk.Indices.Num() / 3);
		TestFalse(TEXT("Every triangle obstacle-only"), Chunk.TriangleAreas.Contains(CustomNavigation::Area::Walkable));
		TestEqual(TEXT("Obstacle-only cube has no volume"), Chunk.SolidVolumes.Num(), 0);
	}

	// Simple collision needs the CustomNavigationChaos backend: the core backend warns and adds nothing.
	{
		FCustomNavStaticMeshProviderFilter Filter;
		Filter.CollisionSource = ECustomNavMeshCollisionSource::SimpleOnly;
		FCustomNavDiagnostics Diagnostics;
		const FCustomNavGeometryChunk Chunk =
			CollectComponent(Env.SpawnMesh(Cube, FTransform::Identity), Filter, Diagnostics);
		TestEqual(TEXT("SimpleOnly adds nothing"), Chunk.Indices.Num(), 0);
		TestTrue(TEXT("SimpleOnly reported"), Diagnostics.Contains(ECustomNavDiagnosticCode::CollisionUnavailable));

		UStaticMesh* SimpleAsComplex = MakeTransientMesh();
		SimpleAsComplex->GetBodySetup()->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		FCustomNavDiagnostics DefaultDiagnostics;
		const FCustomNavGeometryChunk DefaultChunk =
			CollectComponent(Env.SpawnMesh(SimpleAsComplex, FTransform::Identity), FCustomNavStaticMeshProviderFilter(),
				DefaultDiagnostics);
		TestEqual(TEXT("Simple used as complex adds nothing"), DefaultChunk.Indices.Num(), 0);
		TestTrue(TEXT("Simple used as complex reported"),
			DefaultDiagnostics.Contains(ECustomNavDiagnosticCode::CollisionUnavailable));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Where the triangles come from: the complex collision mesh override, baked data and the simulated cooked build
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavStaticMeshTriangleSourceTest, "CustomNavigation.StaticMeshes.TriangleSource",
	CustomNavigationStaticMeshTests::Flags)

bool FCustomNavStaticMeshTriangleSourceTest::RunTest(const FString& Parameters)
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

	// No render data, no override: nothing to read.
	{
		FCustomNavDiagnostics Diagnostics;
		const FCustomNavGeometryChunk Chunk = CollectComponent(Env.SpawnMesh(MakeTransientMesh(), FTransform::Identity),
			FCustomNavStaticMeshProviderFilter(), Diagnostics);
		TestEqual(TEXT("Mesh without triangles adds nothing"), Chunk.Indices.Num(), 0);
		TestTrue(TEXT("Mesh without triangles reported"),
			Diagnostics.Contains(ECustomNavDiagnosticCode::CollisionUnavailable));
	}

#if WITH_EDITORONLY_DATA
	// The complex collision mesh override is read in place of the mesh itself.
	{
		UStaticMesh* Overridden = MakeTransientMesh();
		Overridden->ComplexCollisionMesh = Cube;
		const FCustomNavGeometryChunk Chunk =
			CollectComponent(Env.SpawnMesh(Overridden, FTransform(FVector(0.0, 0.0, 50.0))));
		TestEqual(TEXT("Override mesh triangles read"), Chunk.Indices.Num(), CubeMeshIndices);
	}
#endif

	// Simulated cooked build: baked triangles are read; without them, a mesh without CPU access is reported.
	{
		const FSimulatedCookedBuild Cooked;
		UStaticMesh* Baked = MakeTransientMesh();
		AddBakedTriangle(*Baked);
		const FTransform ToWorld(FVector(100.0, 0.0, 0.0));
		const FCustomNavGeometryChunk BakedChunk = CollectComponent(Env.SpawnMesh(Baked, ToWorld));
		TestEqual(TEXT("Baked triangle read"), BakedChunk.Indices.Num(), TriangleIndices);
		TestTrue(TEXT("Baked triangle transformed"), ContainsPoint(BakedChunk.Vertices, ToWorld.GetLocation()));

		FCustomNavDiagnostics Diagnostics;
		const FCustomNavGeometryChunk NotBakedChunk =
			CollectComponent(Env.SpawnMesh(MakeTransientMesh(), FTransform::Identity),
				FCustomNavStaticMeshProviderFilter(), Diagnostics);
		TestEqual(TEXT("Mesh without baked data adds nothing"), NotBakedChunk.Indices.Num(), 0);
		TestTrue(TEXT("Missing baked data explained"),
			Diagnostics.ToString().Contains(TEXT("Custom Navigation Collision Data")));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Provider: registration, change reports, filtering, missing collision, deduplication, destroyed components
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

	// Instanced components are refused; actor registration skips them.
	{
		AActor* Actor = Env.World.GetTestWorld()->SpawnActor<AActor>();
		UInstancedStaticMeshComponent* Instanced = NewObject<UInstancedStaticMeshComponent>(Actor);
		Actor->SetRootComponent(Instanced);
		Instanced->RegisterComponent();
		TestFalse(TEXT("Instanced component is refused"), Provider.RegisterComponent(Instanced));
		TestEqual(TEXT("Actor registration skips instanced components"), Provider.RegisterActor(Actor), 0);
	}

	// Two providers with the shared default domain see the same component: it is collected once, without a conflict.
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
		TestFalse(TEXT("Shared component is no conflict"), Collector.HasConflict());
		TestTrue(TEXT("Duplicate reported"), Diagnostics.Contains(ECustomNavDiagnosticCode::DuplicateSourceSkipped));
	}

	// Providers with different filters contribute side by side instead of conflicting.
	{
		FCustomNavStaticMeshGeometryProvider Walkable;
		FCustomNavStaticMeshGeometryProvider ObstacleOnly;
		FCustomNavStaticMeshProviderFilter ObstacleFilter;
		ObstacleFilter.Area = CustomNavigation::Area::Null;
		ObstacleOnly.SetFilter(ObstacleFilter);
		TestTrue(TEXT("Walkable provider registers"), Walkable.RegisterComponent(Component));
		TestTrue(TEXT("Obstacle-only provider registers"), ObstacleOnly.RegisterComponent(Component));
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		Walkable.CollectGeometry(Request, Collector, Diagnostics);
		ObstacleOnly.CollectGeometry(Request, Collector, Diagnostics);
		TestEqual(TEXT("Different filters give two chunks"), Collector.GetChunks().Num(), 2);
		TestFalse(TEXT("Different filters are no conflict"), Collector.HasConflict());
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
	// Walkable: the floor (top at Z = 0, a 20 m cube scaled flat), a tower, and a platform too low to walk under.
	// Obstacle-only: a cube turned by 45 degrees and a pillar.
	UStaticMeshComponent* Floor =
		Env.SpawnMesh(Cube, FTransform(FRotator::ZeroRotator, FVector(0.0, 0.0, -10.0), FVector(20.0, 20.0, 0.2)));
	UStaticMeshComponent* Tower =
		Env.SpawnMesh(Cube, FTransform(FRotator::ZeroRotator, FVector(-600.0, -600.0, 150.0), FVector(3.0, 3.0, 3.0)));
	UStaticMeshComponent* Obstacle =
		Env.SpawnMesh(Cube, FTransform(FRotator(0.0, 45.0, 0.0), FVector(0.0, 0.0, 150.0), FVector(4.0, 4.0, 3.0)));
	UStaticMeshComponent* Platform =
		Env.SpawnMesh(Cube, FTransform(FRotator::ZeroRotator, FVector(600.0, 0.0, 40.0), FVector(2.0, 6.0, 0.8)));
	const FVector2D PillarCenter(-600.0, 600.0);
	UStaticMeshComponent* Pillar = Env.SpawnMesh(
		Cylinder, FTransform(FRotator::ZeroRotator, FVector(PillarCenter, 150.0), FVector(2.0, 2.0, 3.0)));
	TestEqual(TEXT("Floor actor registers"), Env.Provider->RegisterActor(Floor->GetOwner()), 1);
	TestTrue(TEXT("Tower registers"), Env.Provider->RegisterComponent(Tower));
	TestTrue(TEXT("Platform registers"), Env.Provider->RegisterComponent(Platform));
	TestTrue(TEXT("Obstacle registers"), Env.Obstacles->RegisterComponent(Obstacle));
	TestTrue(TEXT("Pillar registers"), Env.Obstacles->RegisterComponent(Pillar));
	Env.RequestRegion();
	FCustomNavRegionMeshPtr Mesh = Env.Rebuild();
	if (!TestTrue(FString::Printf(TEXT("Static meshes build\n%s"), *Env.DescribeLastBuild()), Mesh.IsValid()))
	{
		return false;
	}

	// Complex collision has no inside: obstacle-only meshes are marked by their own triangles only, so the checks
	// below look at their walls, not at the floor they enclose.
	const double Clear = 200.0 * UE_DOUBLE_SQRT_2 + Settings.AgentRadius + ClearSlack;
	const FVector2D WallMidpoint(100.0 * UE_DOUBLE_SQRT_2, 100.0 * UE_DOUBLE_SQRT_2);
	TestFalse(TEXT("No floor navmesh at the rotated obstacle's wall"), IsFloorWalkable(*Mesh, WallMidpoint));
	TestFalse(TEXT("Obstacle-only top is not walkable"), IsCovered(*Mesh, FVector2D(0.0, 0.0), 250.0, 350.0));
	TestTrue(TEXT("Floor walkable at -X of the obstacle"), IsFloorWalkable(*Mesh, FVector2D(-Clear, 0.0)));
	TestTrue(TEXT("Floor walkable at +Y of the obstacle"), IsFloorWalkable(*Mesh, FVector2D(0.0, Clear)));
	TestTrue(TEXT("Floor walkable at -Y of the obstacle"), IsFloorWalkable(*Mesh, FVector2D(0.0, -Clear)));

	TestTrue(TEXT("Tower top is walkable"), IsCovered(*Mesh, FVector2D(-600.0, -600.0), 250.0, 350.0));

	TestFalse(TEXT("No floor navmesh under the scaled platform"), IsFloorWalkable(*Mesh, FVector2D(600.0, 100.0)));
	TestTrue(TEXT("Scaled platform top is walkable"), IsCovered(*Mesh, FVector2D(600.0, 0.0), 60.0, 100.0));
	TestTrue(TEXT("Floor walkable beyond the scaled side"),
		IsFloorWalkable(*Mesh, FVector2D(600.0, 300.0 + Settings.AgentRadius + ClearSlack)));

	TestFalse(
		TEXT("No floor navmesh at the pillar's wall"), IsFloorWalkable(*Mesh, PillarCenter + FVector2D(100.0, 0.0)));
	TestTrue(TEXT("Floor walkable beside the pillar"),
		IsFloorWalkable(*Mesh, PillarCenter + FVector2D(100.0 + Settings.AgentRadius + ClearSlack, 0.0)));

	// Move, then rotate and scale the obstacle: the old place opens up, the new one is blocked.
	Obstacle->SetWorldLocation(FVector(-500.0, 0.0, 150.0));
	Mesh = Env.Rebuild();
	if (TestTrue(TEXT("Moved obstacle builds"), Mesh.IsValid()))
	{
		TestTrue(TEXT("Old obstacle place walkable"), IsFloorWalkable(*Mesh, FVector2D(0.0, 0.0)));
		TestFalse(TEXT("New obstacle place blocked"), IsFloorWalkable(*Mesh, FVector2D(-500.0, 0.0) + WallMidpoint));
	}
	const FVector2D AlongX(-500.0 + 400.0, 0.0);
	Obstacle->SetWorldRotation(FRotator::ZeroRotator);
	Obstacle->SetWorldScale3D(FVector(8.0, 2.0, 3.0));
	Mesh = Env.Rebuild();
	if (TestTrue(TEXT("Rotated and scaled obstacle builds"), Mesh.IsValid()))
	{
		TestFalse(TEXT("Stretched obstacle blocks along X"), IsFloorWalkable(*Mesh, AlongX));
		TestTrue(TEXT("Narrowed obstacle frees Y"),
			IsFloorWalkable(*Mesh, FVector2D(-500.0, 100.0 + Settings.AgentRadius + ClearSlack)));
	}

	// Remove the obstacle, destroy the platform's actor: both places are plain floor again.
	Env.Obstacles->UnregisterComponent(Obstacle);
	Platform->GetOwner()->Destroy();
	Mesh = Env.Rebuild();
	if (TestTrue(TEXT("Build after removal"), Mesh.IsValid()))
	{
		TestTrue(TEXT("Removed obstacle place walkable"), IsFloorWalkable(*Mesh, FVector2D(-500.0, 0.0)));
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
	UStaticMeshComponent* Block =
		Env.SpawnMesh(Cube, FTransform(FRotator::ZeroRotator, FVector(0.0, 0.0, 150.0), FVector(4.0, 4.0, 3.0)));
	Actor->RegisterMeshActor(Floor->GetOwner());
	TestEqual(TEXT("A mesh actor adds the debug actor's provider"), Env.Subsystem->NumGeometryProviders(),
		ProvidersBefore + 1);
	Actor->RegisterMeshComponent(Block);
	TestEqual(TEXT("A second mesh shares the provider"), Env.Subsystem->NumGeometryProviders(), ProvidersBefore + 1);

	Env.Key = Actor->GetRegionKey();
	const FCustomNavRegionMeshPtr Mesh = Env.BuildUntilIdle();
	if (TestTrue(FString::Printf(TEXT("Debug actor region builds\n%s"), *Env.DescribeLastBuild()), Mesh.IsValid()))
	{
		TestTrue(TEXT("Floor walkable away from the block"), IsFloorWalkable(*Mesh, FVector2D(0.0, 500.0)));
		TestTrue(TEXT("Block top walkable"), IsCovered(*Mesh, FVector2D(0.0, 0.0), 250.0, 350.0));
	}

	Actor->UnregisterMeshComponent(Block);
	Actor->UnregisterMeshActor(Floor->GetOwner());
	TestEqual(TEXT("The last mesh gone releases the provider"), Env.Subsystem->NumGeometryProviders(), ProvidersBefore);
	Actor->Destroy();
	return true;
}

#endif
