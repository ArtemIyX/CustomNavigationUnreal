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
#include "Navigation/CustomNavigationStaticMeshProviderFactories.h"
#include "Navigation/CustomNavigationStaticMeshProviderFactory.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CustomNavigationChaosTests
{
constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
/** Distance within which two vertices count as the same point [cm]. */
constexpr double PointTolerance = 0.01;
/** Half size of the engine's basic shapes (100 cm cube, sphere and cylinder) [cm]. */
constexpr double ShapeHalfSize = 50.0;
/** Slack for tessellated round shapes [cm]. */
constexpr double ShapeTolerance = 1.0;
constexpr int32 BoxCorners = 8;
constexpr int32 BoxIndices = 36;
/** The engine cube splits every face into 2 x 2 quads: 6 faces x 8 triangles. */
constexpr int32 CubeMeshIndices = 144;
constexpr int32 BoxFootprintCorners = 4;
/** Radius of the sphere that probes the live physics body [cm]. */
constexpr float ProbeRadius = 0.1f;
/** Distance inside and outside the exported surface at which the live body is probed [cm]. */
constexpr double SurfaceTolerance = 2.0;
const TCHAR* const CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
const TCHAR* const SpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
const TCHAR* const CylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");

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

/** Height of the solid volume of a chunk that holds exactly one; 0 otherwise. */
double GetVolumeHeight(const FCustomNavGeometryChunk& Chunk)
{
	if (Chunk.SolidVolumes.Num() != 1)
	{
		return 0.0;
	}
	return Chunk.SolidVolumes[0].MaxZ - Chunk.SolidVolumes[0].MinZ;
}

struct FChaosEnv
{
	FTestWorldWrapper World;

	bool Init(FAutomationTestBase& Test)
	{
		if (!World.CreateTestWorld(EWorldType::Game))
		{
			World.ForwardErrorMessages(&Test);
			return false;
		}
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
};

FCustomNavGeometryChunk CollectSingleChunk(
	FCustomNavChaosStaticMeshProvider& Provider, FCustomNavDiagnostics& OutDiagnostics)
{
	constexpr double WideHalfSize = 5000.0;
	FCustomNavGeometryRequest Request;
	Request.WorldBounds = FBox(FVector(-WideHalfSize), FVector(WideHalfSize));
	FCustomNavGeometryCollector Collector(OutDiagnostics);
	if (Provider.CollectGeometry(Request, Collector, OutDiagnostics) != ECustomNavCollectStatus::Success)
	{
		return FCustomNavGeometryChunk();
	}
	return Collector.GetChunks().Num() == 1 ? Collector.GetChunks()[0] : FCustomNavGeometryChunk();
}

FCustomNavGeometryChunk CollectComponent(UStaticMeshComponent* Component,
	const FCustomNavStaticMeshProviderFilter& Filter, FCustomNavDiagnostics& OutDiagnostics)
{
	FCustomNavChaosStaticMeshProvider Provider;
	Provider.SetFilter(Filter);
	if (!Provider.RegisterComponent(Component))
	{
		return FCustomNavGeometryChunk();
	}
	return CollectSingleChunk(Provider, OutDiagnostics);
}

FCustomNavGeometryChunk CollectComponent(UStaticMeshComponent* Component)
{
	FCustomNavDiagnostics Diagnostics;
	return CollectComponent(Component, FCustomNavStaticMeshProviderFilter(), Diagnostics);
}

/** Transient mesh with an empty body setup and no render data. */
UStaticMesh* MakeTransientMesh()
{
	UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage());
	Mesh->SetBodySetup(NewObject<UBodySetup>(Mesh));
	return Mesh;
}

/** Exported shape of one component, checked against the component's live physics body. */
struct FSurfaceProbe
{
	FString Name;
	const UStaticMeshComponent* Component = nullptr;
	const FCustomNavGeometryChunk* Chunk = nullptr;
};

/** Furthest exported vertex from Center along Direction. */
double GetSupport(const TArray<FVector>& Vertices, const FVector& Center, const FVector& Direction)
{
	double Support = TNumericLimits<double>::Lowest();
	for (const FVector& Vertex : Vertices)
	{
		Support = FMath::Max(Support, FVector::DotProduct(Vertex - Center, Direction));
	}
	return Support;
}

bool OverlapsBody(const UStaticMeshComponent& Component, const FVector& Point)
{
	return Component.GetBodyInstance()->OverlapTest(Point, FQuat::Identity, FCollisionShape::MakeSphere(ProbeRadius));
}

/**
 * The live body must contain the point just inside the exported surface along Direction and miss the one just outside.
 * Directions are axes of symmetry of the shape, where the tessellated surface touches the true one, so the exported
 * centre plus the support along them lies on the surface.
 */
void ProbeSurface(FAutomationTestBase& Test, const FSurfaceProbe& Probe, const FVector& Direction)
{
	const FVector Center = FBox(Probe.Chunk->Vertices).GetCenter();
	const double Support = GetSupport(Probe.Chunk->Vertices, Center, Direction);
	const FVector Inside = Center + Direction * (Support - SurfaceTolerance);
	const FVector Outside = Center + Direction * (Support + SurfaceTolerance);
	Test.TestTrue(FString::Printf(TEXT("%s: body contains %s"), *Probe.Name, *Inside.ToString()),
		OverlapsBody(*Probe.Component, Inside));
	Test.TestFalse(FString::Printf(TEXT("%s: body misses %s"), *Probe.Name, *Outside.ToString()),
		OverlapsBody(*Probe.Component, Outside));
}

/** Probes both ways along each axis of Rotation. */
void ProbeAxes(FAutomationTestBase& Test, const FSurfaceProbe& Probe, const FQuat& Rotation)
{
	const FVector Axes[] = {Rotation.GetAxisX(), Rotation.GetAxisY(), Rotation.GetAxisZ()};
	for (const FVector& Axis : Axes)
	{
		ProbeSurface(Test, Probe, Axis);
		ProbeSurface(Test, Probe, -Axis);
	}
}
}

// ---------------------------------------------------------------------------------------------------------------------
// The plugin registers its backend, which the core then prefers over its own
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavChaosFactoryTest, "CustomNavigation.Chaos.Factory", CustomNavigationChaosTests::Flags)

bool FCustomNavChaosFactoryTest::RunTest(const FString& Parameters)
{
	static const FName ChaosBackend(TEXT("Chaos"));
	const ICustomNavStaticMeshProviderFactory* Factory = FCustomNavStaticMeshProviderFactories::FindBestFactory();
	if (!TestNotNull(TEXT("A backend is registered"), Factory))
	{
		return false;
	}
	TestEqual(TEXT("Chaos backend preferred"), Factory->GetBackendName(), ChaosBackend);
	const TSharedRef<FCustomNavStaticMeshProviderBase> Provider = FCustomNavStaticMeshProviderFactories::CreateProvider();
	TestEqual(TEXT("Provider has the Chaos domain"), Provider->GetDomain(),
		FCustomNavChaosStaticMeshProvider::GetDefaultDomain());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Simple shapes: transform, winding, solid volumes and the physics engine's scaling of round shapes
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavChaosSimpleShapesTest, "CustomNavigation.Chaos.SimpleShapes", CustomNavigationChaosTests::Flags)

bool FCustomNavChaosSimpleShapesTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationChaosTests;
	FChaosEnv Env;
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
			TestEqual(TEXT("Footprint has 4 points"), Volume.Footprint.Num(), BoxFootprintCorners);
		}
	}

	// Sphere and cylinder: closed, outward, one volume, every vertex within the scaled shape.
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

	// A non-uniformly scaled sphere stays a sphere, as in the physics engine.
	{
		const FVector Scale(1.0, 2.0, 3.0);
		const FCustomNavGeometryChunk Chunk = CollectComponent(
			Env.SpawnMesh(Sphere, FTransform(FRotator::ZeroRotator, FVector(0.0, 600.0, 200.0), Scale)));
		const TArray<FKSphereElem>& Spheres = Sphere->GetBodySetup()->AggGeom.SphereElems;
		if (TestEqual(TEXT("Sphere mesh has one simple sphere"), Spheres.Num(), 1))
		{
			const FKSphereElem Scaled = Spheres[0].GetFinalScaled(Scale, FTransform::Identity);
			TestEqual(TEXT("Scaled sphere height"), GetVolumeHeight(Chunk), 2.0 * Scaled.Radius, ShapeTolerance);
		}
	}

	// A non-uniformly scaled capsule takes its largest radial scale, as in the physics engine.
	{
		constexpr float CapsuleRadius = 20.f;
		constexpr float CapsuleLength = 60.f;
		const FVector Scale(1.0, 3.0, 2.0);
		UStaticMesh* Capsule = MakeTransientMesh();
		Capsule->GetBodySetup()->AggGeom.SphylElems.Add(FKSphylElem(CapsuleRadius, CapsuleLength));
		const FCustomNavGeometryChunk Chunk = CollectComponent(
			Env.SpawnMesh(Capsule, FTransform(FRotator::ZeroRotator, FVector(600.0, 600.0, 200.0), Scale)));
		const FKSphylElem Scaled =
			Capsule->GetBodySetup()->AggGeom.SphylElems[0].GetFinalScaled(Scale, FTransform::Identity);
		TestEqual(TEXT("Scaled capsule height"), GetVolumeHeight(Chunk), Scaled.Length + 2.0 * Scaled.Radius,
			ShapeTolerance);
		TestTrue(TEXT("Scaled capsule wound outward"),
			Chunk.Indices.Num() > 0 && IsWoundOutward(Chunk, FVector(600.0, 600.0, 200.0)));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Which collision Default reads: simple shapes, complex as simple, the complex fallback and unsupported shapes
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavChaosCollisionSourceTest, "CustomNavigation.Chaos.CollisionSource", CustomNavigationChaosTests::Flags)

bool FCustomNavChaosCollisionSourceTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationChaosTests;
	constexpr float BoxSize = 100.f;
	FChaosEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, CubePath);
	if (!TestNotNull(TEXT("Cube loads"), Cube))
	{
		return false;
	}

	// A supported box next to a tapered capsule: the box is used, the capsule reported.
	{
		UStaticMesh* Mixed = MakeTransientMesh();
		Mixed->GetBodySetup()->AggGeom.BoxElems.Add(FKBoxElem(BoxSize));
		Mixed->GetBodySetup()->AggGeom.TaperedCapsuleElems.Add(FKTaperedCapsuleElem());
		FCustomNavDiagnostics Diagnostics;
		const FCustomNavGeometryChunk Chunk = CollectComponent(
			Env.SpawnMesh(Mixed, FTransform::Identity), FCustomNavStaticMeshProviderFilter(), Diagnostics);
		TestEqual(TEXT("Supported box collected"), Chunk.Indices.Num(), BoxIndices);
		TestTrue(TEXT("Tapered capsule reported"), Diagnostics.Contains(ECustomNavDiagnosticCode::UnsupportedCollision));
	}

	// Only a tapered capsule and no complex triangles: the fallback finds nothing, and both reasons are reported.
	{
		UStaticMesh* UnsupportedOnly = MakeTransientMesh();
		UnsupportedOnly->GetBodySetup()->AggGeom.TaperedCapsuleElems.Add(FKTaperedCapsuleElem());
		FCustomNavDiagnostics Diagnostics;
		const FCustomNavGeometryChunk Chunk = CollectComponent(
			Env.SpawnMesh(UnsupportedOnly, FTransform::Identity), FCustomNavStaticMeshProviderFilter(), Diagnostics);
		TestEqual(TEXT("Unsupported-only mesh adds no triangles"), Chunk.Indices.Num(), 0);
		TestEqual(TEXT("Unsupported-only mesh adds no volume"), Chunk.SolidVolumes.Num(), 0);
		TestTrue(TEXT("Unsupported-only shape reported"),
			Diagnostics.Contains(ECustomNavDiagnosticCode::UnsupportedCollision));
		TestTrue(TEXT("Missing complex fallback reported"),
			Diagnostics.Contains(ECustomNavDiagnosticCode::CollisionUnavailable));
	}

#if WITH_EDITORONLY_DATA
	// Complex as simple: the complex triangles, even with a simple box present.
	{
		UStaticMesh* ComplexAsSimple = MakeTransientMesh();
		ComplexAsSimple->ComplexCollisionMesh = Cube;
		ComplexAsSimple->GetBodySetup()->AggGeom.BoxElems.Add(FKBoxElem(BoxSize * 2.f));
		ComplexAsSimple->GetBodySetup()->CollisionTraceFlag = CTF_UseComplexAsSimple;
		const FCustomNavGeometryChunk Chunk = CollectComponent(Env.SpawnMesh(ComplexAsSimple, FTransform::Identity));
		TestEqual(TEXT("Complex as simple reads the complex triangles"), Chunk.Indices.Num(), CubeMeshIndices);
		TestEqual(TEXT("Complex as simple has no solid volume"), Chunk.SolidVolumes.Num(), 0);
		TestTrue(TEXT("Complex as simple reads the cube's corner"), ContainsPoint(Chunk.Vertices, FVector(ShapeHalfSize)));
		TestFalse(TEXT("Complex as simple ignores the larger simple box"),
			ContainsPoint(Chunk.Vertices, FVector(2.0 * ShapeHalfSize)));
	}
#endif

	// SimpleOnly on a mesh without simple shapes: nothing, with a warning.
	{
		FCustomNavStaticMeshProviderFilter Filter;
		Filter.CollisionSource = ECustomNavMeshCollisionSource::SimpleOnly;
		FCustomNavDiagnostics Diagnostics;
		const FCustomNavGeometryChunk Chunk =
			CollectComponent(Env.SpawnMesh(MakeTransientMesh(), FTransform::Identity), Filter, Diagnostics);
		TestEqual(TEXT("SimpleOnly without shapes adds nothing"), Chunk.Indices.Num(), 0);
		TestTrue(TEXT("SimpleOnly without shapes reported"),
			Diagnostics.Contains(ECustomNavDiagnosticCode::CollisionUnavailable));
	}
	return true;
}

#if WITH_EDITORONLY_DATA
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavChaosCollisionModeDiagnosticsTest,
	"CustomNavigation.Chaos.CollisionModeDiagnostics", CustomNavigationChaosTests::Flags)

bool FCustomNavChaosCollisionModeDiagnosticsTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationChaosTests;
	FChaosEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, CubePath);
	if (!TestNotNull(TEXT("Cube loads"), Cube))
	{
		return false;
	}
	UStaticMesh* Mesh = MakeTransientMesh();
	Mesh->ComplexCollisionMesh = Cube;
	Mesh->GetBodySetup()->CollisionTraceFlag = CTF_UseSimpleAndComplex;

	FCustomNavChaosStaticMeshProvider Provider;
	UStaticMeshComponent* Component = Env.SpawnMesh(Mesh, FTransform::Identity);
	if (!TestTrue(TEXT("Mesh component registered"), Provider.RegisterComponent(Component)))
	{
		return false;
	}

	FCustomNavDiagnostics DefaultDiagnostics;
	const FCustomNavGeometryChunk DefaultChunk = CollectSingleChunk(Provider, DefaultDiagnostics);
	TestEqual(TEXT("Complex fallback collected"), DefaultChunk.Indices.Num(), CubeMeshIndices);
	TestEqual(TEXT("Complex fallback has no solid volume"), DefaultChunk.SolidVolumes.Num(), 0);
	TestTrue(
		TEXT("Default reports fallback"), DefaultDiagnostics.Contains(ECustomNavDiagnosticCode::CollisionUnavailable));
	TestEqual(TEXT("Complex fallback is no warning"), DefaultDiagnostics.WarningCount, 0);

	FCustomNavStaticMeshProviderFilter Filter;
	Filter.CollisionSource = ECustomNavMeshCollisionSource::ComplexOnly;
	Provider.SetFilter(Filter);
	FCustomNavDiagnostics ComplexDiagnostics;
	const FCustomNavGeometryChunk ComplexChunk = CollectSingleChunk(Provider, ComplexDiagnostics);
	TestEqual(
		TEXT("ComplexOnly collects the same triangle count"), ComplexChunk.Indices.Num(), DefaultChunk.Indices.Num());
	TestTrue(TEXT("ComplexOnly keeps the same chunk key"), ComplexChunk.Key == DefaultChunk.Key);
	TestEqual(TEXT("ComplexOnly keeps the same chunk revision"), ComplexChunk.Revision, DefaultChunk.Revision);
	TestFalse(TEXT("ComplexOnly clears the fallback message"),
		ComplexDiagnostics.Contains(ECustomNavDiagnosticCode::CollisionUnavailable));

	Filter.CollisionSource = ECustomNavMeshCollisionSource::Default;
	Provider.SetFilter(Filter);
	FCustomNavDiagnostics RestoredDiagnostics;
	const FCustomNavGeometryChunk RestoredChunk = CollectSingleChunk(Provider, RestoredDiagnostics);
	TestEqual(TEXT("Restored Default collects the same triangle count"), RestoredChunk.Indices.Num(), CubeMeshIndices);
	TestTrue(TEXT("Restored Default reports fallback"),
		RestoredDiagnostics.Contains(ECustomNavDiagnosticCode::CollisionUnavailable));
	return true;
}
#endif

// ---------------------------------------------------------------------------------------------------------------------
// Components sharing a mesh share its cached shapes: each one still gets them at its own place and scale.
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavChaosSharedShapesTest, "CustomNavigation.Chaos.SharedShapes", CustomNavigationChaosTests::Flags)

bool FCustomNavChaosSharedShapesTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationChaosTests;
	FChaosEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, CubePath);
	if (!TestNotNull(TEXT("Cube loads"), Cube))
	{
		return false;
	}
	const FTransform Transforms[] = {
		FTransform(FRotator(0.0, 30.0, 0.0), FVector(0.0, 0.0, 100.0), FVector(2.0, 1.0, 1.0)),
		FTransform(FRotator(0.0, -60.0, 10.0), FVector(800.0, -300.0, 50.0), FVector(2.0, 1.0, 1.0)),
		FTransform(FRotator::ZeroRotator, FVector(-700.0, 400.0, 0.0), FVector(1.0, 3.0, 0.5)),
	};
	FCustomNavChaosStaticMeshProvider Provider;
	for (const FTransform& ToWorld : Transforms)
	{
		TestTrue(TEXT("Cube registers"), Provider.RegisterComponent(Env.SpawnMesh(Cube, ToWorld)));
	}
	constexpr double WideHalfSize = 5000.0;
	FCustomNavGeometryRequest Request;
	Request.WorldBounds = FBox(FVector(-WideHalfSize), FVector(WideHalfSize));
	FCustomNavDiagnostics Diagnostics;
	FCustomNavGeometryCollector Collector(Diagnostics);
	TestEqual(TEXT("Cubes collect"), Provider.CollectGeometry(Request, Collector, Diagnostics),
		ECustomNavCollectStatus::Success);
	const TArray<FCustomNavGeometryChunk>& Chunks = Collector.GetChunks();
	if (!TestEqual(TEXT("One chunk per cube"), Chunks.Num(), static_cast<int32>(UE_ARRAY_COUNT(Transforms))))
	{
		return false;
	}
	const FVector Half(ShapeHalfSize);
	for (int32 Index = 0; Index < Chunks.Num(); ++Index)
	{
		const FVector Corner = Transforms[Index].TransformPosition(Half);
		TestTrue(FString::Printf(TEXT("Cube %d has its own corner %s"), Index, *Corner.ToString()),
			ContainsPoint(Chunks[Index].Vertices, Corner));
		TestTrue(FString::Printf(TEXT("Cube %d wound outward"), Index),
			IsWoundOutward(Chunks[Index], Transforms[Index].GetLocation()));
		TestEqual(FString::Printf(TEXT("Cube %d has a solid volume"), Index), Chunks[Index].SolidVolumes.Num(), 1);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Exported round shapes under non-uniform scale against the live physics bodies: an offset sphere scaled (4, 1, 1)
// and a rotated, offset capsule. The physics engine sizes both itself; the navigation copy must match it.
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavChaosLiveBodiesTest, "CustomNavigation.Chaos.LiveBodies", CustomNavigationChaosTests::Flags)

bool FCustomNavChaosLiveBodiesTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationChaosTests;
	constexpr float SphereRadius = 50.f;
	constexpr float CapsuleRadius = 20.f;
	constexpr float CapsuleLength = 60.f;
	FChaosEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}

	{
		UStaticMesh* Sphere = MakeTransientMesh();
		Sphere->GetBodySetup()->AggGeom.SphereElems.Add(FKSphereElem(SphereRadius));
		Sphere->GetBodySetup()->AggGeom.SphereElems[0].Center = FVector(10.0, -5.0, 20.0);
		UStaticMeshComponent* Component = Env.SpawnMesh(
			Sphere, FTransform(FRotator::ZeroRotator, FVector(300.0, 200.0, 150.0), FVector(4.0, 1.0, 1.0)));
		const FCustomNavGeometryChunk Chunk = CollectComponent(Component);
		if (!TestTrue(TEXT("Sphere has a physics body"), Component->GetBodyInstance()->IsValidBodyInstance())
			|| !TestTrue(TEXT("Sphere exported"), Chunk.Indices.Num() > 0))
		{
			return false;
		}
		const FBox Live = Component->GetBodyInstance()->GetBodyBounds();
		const FBox Exported(Chunk.Vertices);
		TestTrue(FString::Printf(TEXT("Sphere centre %s matches the body's %s"), *Exported.GetCenter().ToString(),
					 *Live.GetCenter().ToString()),
			Exported.GetCenter().Equals(Live.GetCenter(), SurfaceTolerance));
		TestTrue(FString::Printf(TEXT("Sphere extent %s matches the body's %s"), *Exported.GetExtent().ToString(),
					 *Live.GetExtent().ToString()),
			Exported.GetExtent().Equals(Live.GetExtent(), SurfaceTolerance));
		ProbeAxes(*this, FSurfaceProbe{TEXT("Sphere"), Component, &Chunk}, FQuat::Identity);
	}

	{
		UStaticMesh* Capsule = MakeTransientMesh();
		Capsule->GetBodySetup()->AggGeom.SphylElems.Add(FKSphylElem(CapsuleRadius, CapsuleLength));
		Capsule->GetBodySetup()->AggGeom.SphylElems[0].Center = FVector(15.0, 20.0, -10.0);
		const FTransform ToWorld(FRotator(40.0, 30.0, 0.0), FVector(-400.0, 250.0, 200.0), FVector(1.0, 3.0, 2.0));
		UStaticMeshComponent* Component = Env.SpawnMesh(Capsule, ToWorld);
		const FCustomNavGeometryChunk Chunk = CollectComponent(Component);
		if (!TestTrue(TEXT("Capsule has a physics body"), Component->GetBodyInstance()->IsValidBodyInstance())
			|| !TestTrue(TEXT("Capsule exported"), Chunk.Indices.Num() > 0))
		{
			return false;
		}
		// The body's bounds are centred on the capsule whatever its rotation, even where they are not tight.
		const FVector LiveCenter = Component->GetBodyInstance()->GetBodyBounds().GetCenter();
		const FVector ExportedCenter = FBox(Chunk.Vertices).GetCenter();
		TestTrue(FString::Printf(TEXT("Capsule centre %s matches the body's %s"), *ExportedCenter.ToString(),
					 *LiveCenter.ToString()),
			ExportedCenter.Equals(LiveCenter, SurfaceTolerance));
		ProbeAxes(*this, FSurfaceProbe{TEXT("Capsule"), Component, &Chunk}, ToWorld.GetRotation());
	}
	return true;
}

#endif
