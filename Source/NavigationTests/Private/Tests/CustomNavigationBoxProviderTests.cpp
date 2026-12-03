// Created by Stalker7274

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Navigation/CustomNavigationGeometryProvider.h"
#include "Navigation/CustomNavigationBoxGeometryProvider.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Navigation/Debug/CustomNavigationDebugActor.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CustomNavigationBoxTests
{
constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
/** Polygons whose highest vertex is below this count as floor level [cm]. */
constexpr double FloorLevelMaxZ = 40.0;
/** Upper bound of the build region and safety limit for scheduler passes. */
constexpr double RegionHalfSize = 1100.0;
constexpr int32 MaxSchedulerPasses = 8;
/** Small enough to look upright, but it lifts the ends of a long box by more than the two height cells a volume keeps. */
constexpr double ShallowPitchDegrees = 0.8;
/** Distance within which two vertices count as the same point [cm]. */
constexpr double PointTolerance = 0.01;
/** More boxes than the provider queues separately, so the queue has to merge. */
constexpr int32 OverflowBoxCount = 260;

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

/** Every triangle of a closed box faces away from the box centre. */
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

FCustomNavGeometryChunk CollectOrientedBox(const FTransform& BoxToWorld, const FVector& Extent)
{
	FCustomNavDiagnostics Diagnostics;
	FCustomNavGeometryCollector Collector(Diagnostics);
	if (!Collector.AddOrientedBox(FCustomNavSourceKey(TEXT("Test"), 1), 1, BoxToWorld, Extent))
	{
		return FCustomNavGeometryChunk();
	}
	return Collector.GetChunks().Num() == 1 ? Collector.GetChunks()[0] : FCustomNavGeometryChunk();
}

/** Test world with the subsystem in manual mode and one box provider. */
struct FBoxEnv
{
	FTestWorldWrapper World;
	UCustomNavigationWorldSubsystem* Subsystem = nullptr;
	TSharedRef<TArray<TUniqueFunction<void()>>> Jobs = MakeShared<TArray<TUniqueFunction<void()>>>();
	TSharedRef<FCustomNavBoxGeometryProvider> Provider = MakeShared<FCustomNavBoxGeometryProvider>();
	FCustomNavRegionKey Key = FCustomNavRegionKey(TEXT("Boxes"), TEXT("Default"));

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

	UBoxComponent* SpawnBox(const FTransform& BoxToWorld, const FVector& Extent) const
	{
		AActor* Actor = World.GetTestWorld()->SpawnActor<AActor>();
		UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
		Box->SetBoxExtent(Extent, false);
		Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Actor->SetRootComponent(Box);
		Box->RegisterComponent();
		Box->SetWorldTransform(BoxToWorld);
		return Box;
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

	/** Reports box changes like a provider owner must, then builds until nothing is pending. */
	FCustomNavRegionMeshPtr Rebuild()
	{
		InvalidateChanges();
		return BuildUntilIdle();
	}

	void InvalidateChanges()
	{
		TArray<FBox> DirtyBounds;
		Provider->GatherChanges(DirtyBounds);
		for (const FBox& Bounds : DirtyBounds)
		{
			Subsystem->InvalidateGeometry(Bounds);
		}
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
		Request.WorldBounds =
			FBox(FVector(-RegionHalfSize, -RegionHalfSize, -100.0), FVector(RegionHalfSize, RegionHalfSize, 600.0));
		Subsystem->RequestRegionBuild(Request);
	}
};
}

// ---------------------------------------------------------------------------------------------------------------------
// Box geometry: transform, winding and solid volume
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavBoxGeometryTest, "CustomNavigation.Boxes.Geometry", CustomNavigationBoxTests::Flags)

bool FCustomNavBoxGeometryTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationBoxTests;
	const FVector Extent(50.0, 80.0, 20.0);

	// Rotated and non-uniformly scaled: every corner is the transformed local corner, faces point outward.
	{
		const FTransform BoxToWorld(FRotator(0.0, 30.0, 20.0), FVector(100.0, 200.0, 300.0), FVector(2.0, 0.5, 1.5));
		const FCustomNavGeometryChunk Chunk = CollectOrientedBox(BoxToWorld, Extent);
		TestEqual(TEXT("8 corners"), Chunk.Vertices.Num(), 8);
		TestEqual(TEXT("12 triangles"), Chunk.Indices.Num(), 36);
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			const FVector Local((Corner & 1) ? Extent.X : -Extent.X, (Corner & 2) ? Extent.Y : -Extent.Y,
				(Corner & 4) ? Extent.Z : -Extent.Z);
			const FVector Expected = BoxToWorld.TransformPosition(Local);
			TestTrue(FString::Printf(TEXT("Corner %d at %s"), Corner, *Expected.ToString()),
				ContainsPoint(Chunk.Vertices, Expected));
		}
		TestTrue(TEXT("Rotated box wound outward"), IsWoundOutward(Chunk, BoxToWorld.GetLocation()));
		TestEqual(TEXT("Tilted box has no solid volume"), Chunk.SolidVolumes.Num(), 0);
	}

	// Mirroring scale keeps outward winding.
	{
		const FTransform BoxToWorld(FRotator(0.0, 10.0, 0.0), FVector::ZeroVector, FVector(-1.0, 2.0, 1.0));
		TestTrue(TEXT("Mirrored box wound outward"),
			IsWoundOutward(CollectOrientedBox(BoxToWorld, Extent), FVector::ZeroVector));
	}

	// Yaw only: a solid volume with the scaled height and a footprint that matches the rotated, scaled box.
	{
		const FTransform BoxToWorld(FRotator(0.0, 45.0, 0.0), FVector(0.0, 0.0, 100.0), FVector(1.0, 1.0, 2.0));
		const FCustomNavGeometryChunk Chunk = CollectOrientedBox(BoxToWorld, Extent);
		if (TestEqual(TEXT("Upright box has a solid volume"), Chunk.SolidVolumes.Num(), 1))
		{
			const FCustomNavSolidVolume& Volume = Chunk.SolidVolumes[0];
			TestEqual(TEXT("Volume bottom"), Volume.MinZ, 100.0 - 40.0, 0.01);
			TestEqual(TEXT("Volume top"), Volume.MaxZ, 100.0 + 40.0, 0.01);
			TestEqual(TEXT("Footprint has 4 points"), Volume.Footprint.Num(), 4);
			for (const FVector2D& Point : Volume.Footprint)
			{
				TestEqual(TEXT("Footprint corner distance"), Point.Size(), FVector2D(Extent.X, Extent.Y).Size(), 0.01);
			}
		}
	}

	// Pitch 90: the box X axis is vertical, so the volume height comes from Extent.X.
	{
		const FTransform BoxToWorld(FRotator(90.0, 0.0, 0.0), FVector::ZeroVector);
		const FCustomNavGeometryChunk Chunk = CollectOrientedBox(BoxToWorld, Extent);
		if (TestEqual(TEXT("Box on its side has a solid volume"), Chunk.SolidVolumes.Num(), 1))
		{
			TestEqual(TEXT("Height from the vertical X axis"), Chunk.SolidVolumes[0].MaxZ - Chunk.SolidVolumes[0].MinZ,
				2.0 * Extent.X, 0.01);
		}
	}

	// Slightly pitched: a flat-topped prism would cut into the low side of the top, so no volume at all.
	{
		const FTransform BoxToWorld(FRotator(ShallowPitchDegrees, 0.0, 0.0), FVector::ZeroVector);
		TestEqual(TEXT("Slightly pitched box has no solid volume"),
			CollectOrientedBox(BoxToWorld, Extent).SolidVolumes.Num(), 0);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Provider: registration, filtering, invalid components, change reports
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavBoxProviderTest, "CustomNavigation.Boxes.Provider", CustomNavigationBoxTests::Flags)

bool FCustomNavBoxProviderTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationBoxTests;
	FBoxEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	FCustomNavGeometryRequest Request;
	Request.WorldBounds = FBox(FVector(-2000.0), FVector(2000.0));
	FCustomNavBoxGeometryProvider& Provider = *Env.Provider;

	// Empty input: collection succeeds with nothing, a build reports NoGeometry.
	{
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		TestEqual(TEXT("Empty provider collects"), Provider.CollectGeometry(Request, Collector, Diagnostics),
			ECustomNavCollectStatus::Success);
		TestEqual(TEXT("Empty provider: no chunks"), Collector.GetChunks().Num(), 0);
		AddExpectedMessage(
			TEXT("not built"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1, false);
		AddExpectedMessage(
			TEXT("finished with"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1, false);
		Env.RequestRegion();
		Env.BuildUntilIdle();
		TestEqual(TEXT("Empty input builds NoGeometry"), Env.Subsystem->GetRegionStatus(Env.Key).LastOutcome,
			ECustomNavBuildStatus::NoGeometry);
	}

	UBoxComponent* Box = Env.SpawnBox(FTransform(FVector(0.0, 0.0, 50.0)), FVector(100.0, 100.0, 50.0));
	TestFalse(TEXT("nullptr is rejected"), Provider.RegisterBox(nullptr));
	TestTrue(TEXT("Box registers"), Provider.RegisterBox(Box));
	TestFalse(TEXT("Second registration is rejected"), Provider.RegisterBox(Box));

	TArray<FBox> Dirty;
	TestEqual(TEXT("New box reports its bounds"), Provider.GatherChanges(Dirty), 1);
	TestTrue(TEXT("Reported bounds"),
		Dirty.Num() == 1 && Dirty[0].Equals(FBox(FVector(-100.0, -100.0, 0.0), FVector(100.0, 100.0, 100.0)), 0.01));
	Dirty.Reset();
	TestEqual(TEXT("Unchanged box reports nothing"), Provider.GatherChanges(Dirty), 0);

	Box->SetWorldLocation(FVector(300.0, 0.0, 50.0));
	TestEqual(TEXT("Moved box reports old and new bounds"), Provider.GatherChanges(Dirty), 2);
	Dirty.Reset();
	Box->SetBoxExtent(FVector(100.0, 200.0, 50.0), false);
	TestEqual(TEXT("Resized box reports old and new bounds"), Provider.GatherChanges(Dirty), 2);
	Dirty.Reset();

	// Filtering
	{
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		Provider.CollectGeometry(Request, Collector, Diagnostics);
		TestEqual(TEXT("Box without collision is skipped"), Collector.GetChunks().Num(), 0);
		TestEqual(TEXT("Filtered box reports its last bounds"), Provider.GatherChanges(Dirty), 1);
		Dirty.Reset();

		FCustomNavBoxProviderFilter Filter;
		Filter.bSkipWithoutCollision = false;
		Provider.SetFilter(Filter);
		FCustomNavGeometryCollector Unfiltered(Diagnostics);
		Provider.CollectGeometry(Request, Unfiltered, Diagnostics);
		TestEqual(TEXT("Filter off: box collected"), Unfiltered.GetChunks().Num(), 1);
		Provider.SetFilter(FCustomNavBoxProviderFilter());
		Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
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
		TestEqual(TEXT("Box outside the request is skipped"), Collector.GetChunks().Num(), 0);
	}

	// Unregistered from the world, then destroyed: skipped safely, reported once, forgotten.
	{
		Box->UnregisterComponent();
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		TestEqual(TEXT("Unregistered component collects"), Provider.CollectGeometry(Request, Collector, Diagnostics),
			ECustomNavCollectStatus::Success);
		TestEqual(TEXT("Unregistered component skipped"), Collector.GetChunks().Num(), 0);
		Box->RegisterComponent();

		Box->DestroyComponent();
		FCustomNavGeometryCollector AfterDestroy(Diagnostics);
		TestEqual(TEXT("Destroyed component collects"), Provider.CollectGeometry(Request, AfterDestroy, Diagnostics),
			ECustomNavCollectStatus::Success);
		TestEqual(TEXT("Destroyed component skipped"), AfterDestroy.GetChunks().Num(), 0);
		// The bounds were queued when the unregistered box was collected; destroying it adds nothing.
		TestEqual(TEXT("Bounds from before leaving the world reported once"), Provider.GatherChanges(Dirty), 1);
		TestEqual(TEXT("Destroyed box forgotten"), Provider.NumBoxes(), 0);
		Dirty.Reset();
	}

	// Actor registration and unregistration
	{
		UBoxComponent* Other = Env.SpawnBox(FTransform::Identity, FVector(50.0));
		TestEqual(TEXT("Actor registers its box"), Provider.RegisterActor(Other->GetOwner()), 1);
		Provider.GatherChanges(Dirty);
		Dirty.Reset();
		TestEqual(TEXT("nullptr actor unregisters nothing"), Provider.UnregisterActor(nullptr), 0);
		TestEqual(TEXT("Actor unregisters its box"), Provider.UnregisterActor(Other->GetOwner()), 1);
		TestEqual(TEXT("Unregistered box reports its last bounds"), Provider.GatherChanges(Dirty), 1);
		Dirty.Reset();
	}

	// Source keys follow the live object: a rename keeps the key, a new box at the old path gets its own.
	{
		UBoxComponent* First = Env.SpawnBox(FTransform(FVector(0.0, 0.0, 50.0)), FVector(50.0));
		TestTrue(TEXT("First box registers"), Provider.RegisterBox(First));
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Before(Diagnostics);
		Provider.CollectGeometry(Request, Before, Diagnostics);
		const FString KeyBefore = Before.GetChunks().Num() == 1 ? Before.GetChunks()[0].Key.ToString() : FString();

		const FName OldName = First->GetFName();
		First->Rename(TEXT("RenamedBox"));
		UBoxComponent* Second = NewObject<UBoxComponent>(First->GetOwner(), OldName);
		Second->SetBoxExtent(FVector(60.0), false);
		Second->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Second->RegisterComponent();
		Second->SetWorldLocation(FVector(20.0, 0.0, 50.0));
		TestTrue(TEXT("Second box registers"), Provider.RegisterBox(Second));

		FCustomNavGeometryCollector After(Diagnostics);
		TestEqual(TEXT("Renamed box and a new box at its old path collect"),
			Provider.CollectGeometry(Request, After, Diagnostics), ECustomNavCollectStatus::Success);
		if (TestEqual(TEXT("Two separate sources"), After.GetChunks().Num(), 2))
		{
			TestEqual(TEXT("Rename keeps the source key"), After.GetChunks()[0].Key.ToString(), KeyBefore);
			TestNotEqual(
				TEXT("New box at the old path has its own key"), After.GetChunks()[1].Key.ToString(), KeyBefore);
		}
		TestTrue(TEXT("First box unregisters"), Provider.UnregisterBox(First));
		TestTrue(TEXT("Second box unregisters"), Provider.UnregisterBox(Second));
		Provider.GatherChanges(Dirty);
		Dirty.Reset();
	}

	// A negative extent component is mirrored like its absolute value, so the faces still point outward.
	{
		UBoxComponent* Negative = Env.SpawnBox(FTransform(FVector(0.0, 0.0, 50.0)), FVector(-50.0, 100.0, 50.0));
		TestTrue(TEXT("Box with a negative extent registers"), Provider.RegisterBox(Negative));
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		Provider.CollectGeometry(Request, Collector, Diagnostics);
		if (TestEqual(TEXT("Box with a negative extent collected"), Collector.GetChunks().Num(), 1))
		{
			TestTrue(TEXT("Box with a negative extent wound outward"),
				IsWoundOutward(Collector.GetChunks()[0], Negative->GetComponentLocation()));
		}
		TestTrue(TEXT("Box with a negative extent unregisters"), Provider.UnregisterBox(Negative));
		Provider.GatherChanges(Dirty);
		Dirty.Reset();
	}

	// World origin shift: the boxes moved with the world, which is not reported as a change of every box.
	{
		const FVector Offset(1000.0, -500.0, 0.0);
		UBoxComponent* Shifted = Env.SpawnBox(FTransform(FVector(0.0, 0.0, 50.0)), FVector(50.0));
		TestTrue(TEXT("Shifted box registers"), Provider.RegisterBox(Shifted));
		Provider.GatherChanges(Dirty);
		Dirty.Reset();
		Shifted->SetWorldLocation(Shifted->GetComponentLocation() + Offset);
		Provider.ApplyWorldOriginShift(Offset);
		TestEqual(TEXT("Origin shift reports no box change"), Provider.GatherChanges(Dirty), 0);
		TestTrue(TEXT("Shifted box unregisters"), Provider.UnregisterBox(Shifted));
		Provider.GatherChanges(Dirty);
		Dirty.Reset();
	}

	// Clear with more removed boxes than the queue holds: the overflow is merged, nothing is lost.
	{
		TArray<FBox> AllBounds;
		for (int32 Index = 0; Index < OverflowBoxCount; ++Index)
		{
			UBoxComponent* Many = Env.SpawnBox(FTransform(FVector(Index * 10.0, 0.0, 50.0)), FVector(5.0));
			TestTrue(TEXT("Overflow box registers"), Provider.RegisterBox(Many));
		}
		Provider.GatherChanges(AllBounds);
		Provider.Clear();
		TestEqual(TEXT("Clear removes every box"), Provider.NumBoxes(), 0);
		const int32 NumQueued = Provider.GatherChanges(Dirty);
		TestTrue(TEXT("Queue merged on overflow"), NumQueued > 0 && NumQueued < OverflowBoxCount);
		for (const FBox& Bounds : AllBounds)
		{
			bool bCovered = false;
			for (const FBox& Queued : Dirty)
			{
				bCovered = bCovered || Queued.IsInside(Bounds.GetCenter());
			}
			TestTrue(TEXT("Every removed box is still covered"), bCovered);
		}
		Dirty.Reset();
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Smoke test: floor and boxes through the real build pipeline (manual executor)
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavBoxSmokeTest, "CustomNavigation.Boxes.Smoke", CustomNavigationBoxTests::Flags)

bool FCustomNavBoxSmokeTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationBoxTests;
	FBoxEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	const FCustomNavBuildSettings Settings;
	// Floor top at Z = 0, a tall obstacle turned by 45 degrees, a low box scaled along Y (its top is a separate walkable area).
	UBoxComponent* Floor = Env.SpawnBox(FTransform(FVector(0.0, 0.0, -10.0)), FVector(1000.0, 1000.0, 10.0));
	UBoxComponent* Obstacle =
		Env.SpawnBox(FTransform(FRotator(0.0, 45.0, 0.0), FVector(0.0, 0.0, 150.0)), FVector(200.0, 200.0, 150.0));
	UBoxComponent* Platform =
		Env.SpawnBox(FTransform(FRotator::ZeroRotator, FVector(600.0, 0.0, 40.0), FVector(1.0, 3.0, 1.0)),
			FVector(100.0, 100.0, 40.0));
	TestTrue(TEXT("Floor registers"), Env.Provider->RegisterBox(Floor));
	TestTrue(TEXT("Obstacle registers"), Env.Provider->RegisterBox(Obstacle));
	TestTrue(TEXT("Platform registers"), Env.Provider->RegisterBox(Platform));
	Env.RequestRegion();
	FCustomNavRegionMeshPtr Mesh = Env.Rebuild();
	if (!TestTrue(FString::Printf(
					  TEXT("Boxes build\n%s"), *Env.Subsystem->GetRegionStatus(Env.Key).LastDiagnostics.ToString()),
			Mesh.IsValid()))
	{
		return false;
	}

	// The obstacle is a diamond with corners 283 cm from its centre along X and Y.
	const double Clear = 200.0 * UE_DOUBLE_SQRT_2 + Settings.AgentRadius + 60.0;
	TestFalse(TEXT("No floor navmesh inside the obstacle"), IsFloorWalkable(*Mesh, FVector2D(0.0, 0.0)));
	TestFalse(TEXT("No floor navmesh inside the obstacle (off centre)"), IsFloorWalkable(*Mesh, FVector2D(120.0, 0.0)));
	TestTrue(TEXT("Obstacle top is walkable"), IsCovered(*Mesh, FVector2D(0.0, 0.0), 250.0, 350.0));
	TestTrue(TEXT("Floor walkable at +X of the obstacle"),
		IsFloorWalkable(*Mesh, FVector2D(Clear, 0.0)) || IsFloorWalkable(*Mesh, FVector2D(Clear, -150.0)));
	TestTrue(TEXT("Floor walkable at -X of the obstacle"), IsFloorWalkable(*Mesh, FVector2D(-Clear, 0.0)));
	TestTrue(TEXT("Floor walkable at +Y of the obstacle"), IsFloorWalkable(*Mesh, FVector2D(0.0, Clear)));
	TestTrue(TEXT("Floor walkable at -Y of the obstacle"), IsFloorWalkable(*Mesh, FVector2D(0.0, -Clear)));
	// A rotated square leaves the floor walkable next to its edge midpoints, closer than its corners.
	TestTrue(TEXT("Floor walkable along a rotated edge"),
		IsFloorWalkable(
			*Mesh, FVector2D(150.0 + Settings.AgentRadius, 150.0 + Settings.AgentRadius) + FVector2D(40.0)));

	// The scaled platform covers Y in [-300, 300]: blocked at floor level inside, walkable on top and beyond its scaled side.
	// Its top is kept large on purpose: after erosion a smaller one falls under MinRegionAreaCells and Recast drops it.
	// Only 80 cm high, below AgentHeight: the low clearance filter removes this floor even without a solid volume.
	TestFalse(TEXT("No floor navmesh under the scaled platform"), IsFloorWalkable(*Mesh, FVector2D(600.0, 100.0)));
	TestTrue(TEXT("Scaled platform top is walkable"), IsCovered(*Mesh, FVector2D(600.0, 0.0), 60.0, 100.0));
	TestTrue(TEXT("Floor walkable beyond the scaled side"),
		IsFloorWalkable(*Mesh, FVector2D(600.0, 300.0 + Settings.AgentRadius + 60.0)));

	// Move the obstacle: the old place opens up, the new one is blocked.
	Obstacle->SetWorldLocation(FVector(-500.0, 0.0, 150.0));
	Mesh = Env.Rebuild();
	if (TestTrue(TEXT("Moved obstacle builds"), Mesh.IsValid()))
	{
		TestTrue(TEXT("Old obstacle place walkable"), IsFloorWalkable(*Mesh, FVector2D(0.0, 0.0)));
		TestFalse(TEXT("New obstacle place blocked"), IsFloorWalkable(*Mesh, FVector2D(-500.0, 0.0)));
	}

	// A change while a build is queued: the older build is discarded, only the newest position is published.
	Obstacle->SetWorldLocation(FVector(0.0, 500.0, 150.0));
	Env.InvalidateChanges();
	Env.Subsystem->FlushPendingBuilds();
	Obstacle->SetWorldLocation(FVector(0.0, -500.0, 150.0));
	Env.InvalidateChanges();
	Mesh = Env.BuildUntilIdle();
	if (TestTrue(TEXT("Rebuild after two quick moves"), Mesh.IsValid()))
	{
		TestFalse(TEXT("Latest position blocked"), IsFloorWalkable(*Mesh, FVector2D(0.0, -500.0)));
		TestTrue(TEXT("Intermediate position not used"), IsFloorWalkable(*Mesh, FVector2D(0.0, 500.0)));
		TestTrue(TEXT("Older build discarded"), Env.Subsystem->GetRegionStatus(Env.Key).DiscardedCompletions > 0);
	}

	// Resize the obstacle along its local Y axis (turned by 45 degrees): a point 320 cm out on that axis is free, then blocked.
	const FVector2D AlongLocalY =
		FVector2D(-UE_DOUBLE_INV_SQRT_2, UE_DOUBLE_INV_SQRT_2) * -320.0 + FVector2D(0.0, -500.0);
	TestTrue(TEXT("Point beyond the obstacle walkable before resizing"),
		Mesh.IsValid() && IsFloorWalkable(*Mesh, AlongLocalY));
	Obstacle->SetBoxExtent(FVector(200.0, 400.0, 150.0), false);
	Mesh = Env.Rebuild();
	if (TestTrue(TEXT("Resized obstacle builds"), Mesh.IsValid()))
	{
		TestFalse(TEXT("Resized obstacle blocks more"), IsFloorWalkable(*Mesh, AlongLocalY));
	}

	// Moved out of the region and back between two polls while a build triggered by something else captured the region
	// without it: the build reports what it captured, so the next poll still rebuilds with the box back in place.
	{
		const FVector Real = Obstacle->GetComponentLocation();
		const FVector OutsideRegion(-RegionHalfSize - 600.0, 0.0, Real.Z);
		Obstacle->SetWorldLocation(OutsideRegion);
		Env.Subsystem->InvalidateGeometry(FBox(FVector(900.0, 900.0, -20.0), FVector(1000.0, 1000.0, 0.0)));
		Mesh = Env.BuildUntilIdle();
		TestTrue(TEXT("Build triggered elsewhere captures the region without the box"),
			Mesh.IsValid() && IsFloorWalkable(*Mesh, FVector2D(Real)));
		Obstacle->SetWorldLocation(Real);
		Mesh = Env.Rebuild();
		if (TestTrue(TEXT("Rebuild after moving back"), Mesh.IsValid()))
		{
			TestFalse(TEXT("Real position blocked again"), IsFloorWalkable(*Mesh, FVector2D(Real)));
		}
	}

	// Remove the obstacle and destroy the platform: both places are plain floor again.
	Env.Provider->UnregisterBox(Obstacle);
	Platform->DestroyComponent();
	Mesh = Env.Rebuild();
	if (TestTrue(TEXT("Build after removal"), Mesh.IsValid()))
	{
		TestTrue(TEXT("Removed obstacle place walkable"), IsFloorWalkable(*Mesh, FVector2D(0.0, -500.0)));
		TestTrue(TEXT("Destroyed platform place walkable"), IsFloorWalkable(*Mesh, FVector2D(600.0, 100.0)));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Long, shallow ramp: its top must stay walkable along the whole length
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavBoxShallowRampTest, "CustomNavigation.Boxes.ShallowRamp", CustomNavigationBoxTests::Flags)

bool FCustomNavBoxShallowRampTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationBoxTests;
	FBoxEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	// 60 m long and pitched by 0.8 degrees: the ends of the top are about 40 cm above and below its centre, more than
	// the two height cells a solid volume keeps, so a flat-topped prism would carve away the low end.
	constexpr double RampHalfLength = 3000.0;
	constexpr double RampCenterZ = 200.0;
	constexpr double ProbeX = 2700.0;
	constexpr double TopTolerance = 80.0;
	constexpr double RampHalfWidth = 300.0;
	constexpr double RampHalfThickness = 20.0;
	constexpr double RegionMargin = 200.0;
	UBoxComponent* Ramp =
		Env.SpawnBox(FTransform(FRotator(ShallowPitchDegrees, 0.0, 0.0), FVector(0.0, 0.0, RampCenterZ)),
			FVector(RampHalfLength, RampHalfWidth, RampHalfThickness));
	TestTrue(TEXT("Ramp registers"), Env.Provider->RegisterBox(Ramp));
	Env.Key = FCustomNavRegionKey(TEXT("Ramp"), TEXT("Default"));
	FCustomNavRegionRequest Request;
	Request.Key = Env.Key;
	Request.WorldBounds = FBox(FVector(-RampHalfLength - RegionMargin, -RampHalfWidth - RegionMargin, -100.0),
		FVector(RampHalfLength + RegionMargin, RampHalfWidth + RegionMargin, 600.0));
	Env.Subsystem->RequestRegionBuild(Request);
	const FCustomNavRegionMeshPtr Mesh = Env.Rebuild();
	const FString Diagnostics = Env.Subsystem->GetRegionStatus(Env.Key).LastDiagnostics.ToString();
	if (!TestTrue(FString::Printf(TEXT("Ramp builds\n%s"), *Diagnostics), Mesh.IsValid()))
	{
		return false;
	}
	for (const double X : {-ProbeX, ProbeX})
	{
		TestTrue(FString::Printf(TEXT("Ramp top walkable at X = %.0f"), X),
			IsCovered(*Mesh, FVector2D(X, 0.0), RampCenterZ - TopTolerance, RampCenterZ + TopTolerance));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Obstacle-only box within step height: no walkable top, floor blocked inside and kept clear by the agent radius.
// A box far taller than the region: clipped before Recast, so it still blocks the floor.
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavBoxObstacleOnlyTest, "CustomNavigation.Boxes.ObstacleOnly", CustomNavigationBoxTests::Flags)

bool FCustomNavBoxObstacleOnlyTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationBoxTests;
	FBoxEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	const FCustomNavBuildSettings Settings;
	// 30 cm high and broad: lower than the step height, so Recast's low-hanging-obstacle filter would make its top walkable.
	constexpr double ObstacleHalfSize = 300.0;
	constexpr double ObstacleHalfHeight = 15.0;
	constexpr double ObstacleTopMinZ = 20.0;
	constexpr double ObstacleTopMaxZ = 50.0;
	constexpr double ClearSlack = 60.0;
	// Far beyond float->int range of Recast's height grid at 10 cm cells.
	constexpr double TallHalfHeight = 1.0e12;
	constexpr double TallHalfSize = 100.0;
	const FVector2D TallCenter(-700.0, 0.0);
	// Pitched by 3 degrees (no flat-topped volume possible), its top still lies within the step height everywhere.
	constexpr double TiltedPitchDegrees = 3.0;
	constexpr double TiltedHalfSize = 150.0;
	constexpr double TiltedHalfHeight = 10.0;
	constexpr double TiltedCenterZ = 15.0;
	constexpr double TiltedProbeMinZ = -FloorLevelMaxZ;
	constexpr double TiltedProbeMaxZ = 60.0;
	const FVector2D TiltedCenter(0.0, -700.0);
	// Thinner than a cell and placed between two cell centres (cells of the region start at -1100 every 19 cm, so the
	// nearest centres are 695.5 and 714.5): Recast marks a solid only where a cell centre lies inside it.
	constexpr double StripHalfWidth = 2.5;
	constexpr double StripHalfLength = 200.0;
	constexpr double StripHalfHeight = 15.0;
	const FVector2D StripCenter(700.0, 0.0);
	// Centred on the cell boundary at -397 and so thin that no cell centre is within half a cell of it: only an
	// overlap test catches both cells it touches.
	constexpr double EdgeStripHalfWidth = 0.005;
	constexpr double EdgeStripHalfLength = 150.0;
	const FVector2D EdgeStripCenter(-397.0, 600.0);

	UBoxComponent* Floor = Env.SpawnBox(FTransform(FVector(0.0, 0.0, -10.0)), FVector(1000.0, 1000.0, 10.0));
	TestTrue(TEXT("Floor registers"), Env.Provider->RegisterBox(Floor));
	UBoxComponent* Tall = Env.SpawnBox(FTransform(FVector(TallCenter, 0.0)), FVector(TallHalfSize, TallHalfSize, TallHalfHeight));
	TestTrue(TEXT("Tall box registers"), Env.Provider->RegisterBox(Tall));

	const TSharedRef<FCustomNavBoxGeometryProvider> Obstacles = MakeShared<FCustomNavBoxGeometryProvider>(TEXT("Obstacles"));
	FCustomNavBoxProviderFilter ObstacleFilter;
	ObstacleFilter.Area = CustomNavigation::Area::Null;
	Obstacles->SetFilter(ObstacleFilter);
	Obstacles->SetReportsGeometryChanges(true);
	UBoxComponent* Obstacle = Env.SpawnBox(FTransform(FVector(0.0, 0.0, ObstacleHalfHeight)),
		FVector(ObstacleHalfSize, ObstacleHalfSize, ObstacleHalfHeight));
	TestTrue(TEXT("Obstacle registers"), Obstacles->RegisterBox(Obstacle));
	UBoxComponent* Tilted = Env.SpawnBox(
		FTransform(FRotator(TiltedPitchDegrees, 0.0, 0.0), FVector(TiltedCenter, TiltedCenterZ)),
		FVector(TiltedHalfSize, TiltedHalfSize, TiltedHalfHeight));
	TestTrue(TEXT("Tilted obstacle registers"), Obstacles->RegisterBox(Tilted));
	UBoxComponent* Strip = Env.SpawnBox(FTransform(FVector(StripCenter, StripHalfHeight)),
		FVector(StripHalfWidth, StripHalfLength, StripHalfHeight));
	TestTrue(TEXT("Thin obstacle registers"), Obstacles->RegisterBox(Strip));
	UBoxComponent* EdgeStrip = Env.SpawnBox(FTransform(FVector(EdgeStripCenter, StripHalfHeight)),
		FVector(EdgeStripHalfWidth, EdgeStripHalfLength, StripHalfHeight));
	TestTrue(TEXT("Obstacle on a cell boundary registers"), Obstacles->RegisterBox(EdgeStrip));
	Env.Subsystem->RegisterGeometryProvider(Obstacles); // invalidates everything, so its pending changes do not matter

	Env.RequestRegion();
	const FCustomNavRegionMeshPtr Mesh = Env.Rebuild();
	if (!TestTrue(FString::Printf(
					  TEXT("Obstacles build\n%s"), *Env.Subsystem->GetRegionStatus(Env.Key).LastDiagnostics.ToString()),
			Mesh.IsValid()))
	{
		return false;
	}

	TestFalse(TEXT("Obstacle-only top is not walkable"),
		IsCovered(*Mesh, FVector2D(0.0, 0.0), ObstacleTopMinZ, ObstacleTopMaxZ));
	TestFalse(TEXT("No floor navmesh inside the obstacle"), IsFloorWalkable(*Mesh, FVector2D(0.0, 0.0)));
	TestFalse(TEXT("No floor navmesh near the obstacle edge"), IsFloorWalkable(*Mesh, FVector2D(ObstacleHalfSize - 20.0, 0.0)));
	TestFalse(TEXT("Agent radius kept clear of the obstacle"),
		IsFloorWalkable(*Mesh, FVector2D(0.0, ObstacleHalfSize + Settings.AgentRadius * 0.5)));
	const double Clear = ObstacleHalfSize + Settings.AgentRadius + ClearSlack;
	TestTrue(TEXT("Floor walkable at +X of the obstacle"), IsFloorWalkable(*Mesh, FVector2D(Clear, 0.0)));
	TestTrue(TEXT("Floor walkable at +Y of the obstacle"), IsFloorWalkable(*Mesh, FVector2D(0.0, Clear)));
	TestTrue(TEXT("Floor walkable at -Y of the obstacle"), IsFloorWalkable(*Mesh, FVector2D(0.0, -Clear)));

	for (const double OffsetX : {-TiltedHalfSize * 0.5, 0.0, TiltedHalfSize * 0.5})
	{
		TestFalse(FString::Printf(TEXT("Tilted obstacle-only box not walkable at X offset %.0f"), OffsetX),
			IsCovered(*Mesh, TiltedCenter + FVector2D(OffsetX, 0.0), TiltedProbeMinZ, TiltedProbeMaxZ));
	}
	TestTrue(TEXT("Floor walkable beside the tilted obstacle"),
		IsFloorWalkable(*Mesh, TiltedCenter + FVector2D(0.0, TiltedHalfSize + Settings.AgentRadius + ClearSlack)));

	TestFalse(TEXT("Thin obstacle-only strip blocks the floor"), IsFloorWalkable(*Mesh, StripCenter));
	TestTrue(TEXT("Floor walkable beside the thin strip"),
		IsFloorWalkable(*Mesh, StripCenter + FVector2D(Settings.AgentRadius + ClearSlack, 0.0)));
	TestFalse(TEXT("Obstacle-only strip on a cell boundary blocks the floor"), IsFloorWalkable(*Mesh, EdgeStripCenter));
	TestTrue(TEXT("Floor walkable beside the strip on a cell boundary"),
		IsFloorWalkable(*Mesh, EdgeStripCenter + FVector2D(Settings.AgentRadius + ClearSlack, 0.0)));

	TestFalse(TEXT("No floor navmesh inside the tall box"), IsFloorWalkable(*Mesh, TallCenter));
	TestTrue(TEXT("Floor walkable beside the tall box"),
		IsFloorWalkable(*Mesh, TallCenter + FVector2D(0.0, TallHalfSize + Settings.AgentRadius + ClearSlack)));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The debug actor gives up its box provider when its last box goes: an empty provider that does not report changes
// would add a ProviderChangesNotReported warning to every build in the world.
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavBoxDebugActorProviderTest, "CustomNavigation.Boxes.DebugActorProvider", CustomNavigationBoxTests::Flags)

bool FCustomNavBoxDebugActorProviderTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationBoxTests;
	FBoxEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	UBoxComponent* Floor = Env.SpawnBox(FTransform(FVector(0.0, 0.0, -10.0)), FVector(1000.0, 1000.0, 10.0));
	TestTrue(TEXT("Floor registers"), Env.Provider->RegisterBox(Floor));
	const int32 ProvidersBefore = Env.Subsystem->NumGeometryProviders();

	ACustomNavigationDebugActor* Actor =
		Env.World.GetTestWorld()->SpawnActorDeferred<ACustomNavigationDebugActor>(ACustomNavigationDebugActor::StaticClass(), FTransform::Identity);
	if (!TestNotNull(TEXT("Debug actor spawns"), Actor))
	{
		return false;
	}
	Actor->bUseHardcodedTestScene = false;
	Actor->bAutoDetectBoxChanges = false;
	Actor->bBuildOnBeginPlay = false;
	Actor->bAutoRebuildInEditor = false;
	Actor->FinishSpawning(FTransform::Identity);

	UBoxComponent* Box = Env.SpawnBox(FTransform(FVector(0.0, 0.0, 50.0)), FVector(50.0));
	Actor->RegisterBoxComponent(Box);
	TestEqual(TEXT("A box adds the debug actor's provider"), Env.Subsystem->NumGeometryProviders(), ProvidersBefore + 1);
	Actor->UnregisterBoxComponent(Box);
	TestEqual(TEXT("The last box gone releases the provider"), Env.Subsystem->NumGeometryProviders(), ProvidersBefore);

	Env.RequestRegion();
	const FCustomNavRegionMeshPtr Mesh = Env.Rebuild();
	TestTrue(TEXT("Region builds"), Mesh.IsValid());
	TestFalse(TEXT("No warning about unreported changes"),
		Env.Subsystem->GetRegionStatus(Env.Key).LastDiagnostics.Contains(ECustomNavDiagnosticCode::ProviderChangesNotReported));

	Actor->RegisterBoxComponent(Box);
	TestEqual(TEXT("A box brings the provider back"), Env.Subsystem->NumGeometryProviders(), ProvidersBefore + 1);
	Actor->Destroy();
	return true;
}

#endif
