// Created by Stalker7274

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Engine/World.h"
#include "HAL/ThreadManager.h"
#include "Misc/CoreDelegates.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Navigation/CustomNavigationGeometryProvider.h"
#include "Navigation/CustomNavigationHardcodedProvider.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Navigation/Internal/CustomNavigationSnapshot.h"
#include "Navigation/Internal/CustomNavigationRecastBuilder.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CustomNavigationTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** Failed builds log warnings by design; tests that provoke them ignore these lines. */
	void IgnoreBuildWarnings(FAutomationTestBase& Test)
	{
		Test.AddExpectedMessage(TEXT("not built"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1, false);
		Test.AddExpectedMessage(TEXT("finished with"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1, false);
	}

	FBox TestBounds(double HalfSize = 1000.0)
	{
		return FBox(FVector(-HalfSize, -HalfSize, -200.0), FVector(HalfSize, HalfSize, 600.0));
	}

	FCustomNavGeometryChunk MakePlaneChunk(double HalfSize, double Z = 0.0, bool bFaceUp = true, uint32 PartId = 1)
	{
		FCustomNavGeometryChunk Chunk;
		Chunk.Key = FCustomNavSourceKey(TEXT("Test"), 1, PartId);
		Chunk.Revision = 1;
		Chunk.Vertices = {
			FVector(-HalfSize, -HalfSize, Z), FVector(HalfSize, -HalfSize, Z),
			FVector(HalfSize, HalfSize, Z), FVector(-HalfSize, HalfSize, Z)};
		Chunk.Indices = bFaceUp ? TArray<int32>{0, 1, 2, 0, 2, 3} : TArray<int32>{0, 2, 1, 0, 3, 2};
		return Chunk;
	}

	/** NumFloors walkable planes, Spacing apart, the lowest at Z = 0. */
	TArray<FCustomNavGeometryChunk> MakeFloorStack(int32 NumFloors, double HalfSize, double Spacing)
	{
		TArray<FCustomNavGeometryChunk> Chunks;
		Chunks.Reserve(NumFloors);
		for (int32 Floor = 0; Floor < NumFloors; ++Floor)
		{
			Chunks.Add(MakePlaneChunk(HalfSize, Floor * Spacing, true, static_cast<uint32>(Floor) + 1));
		}
		return Chunks;
	}

	/** Distance between neighbouring islands of MakeIslandGrid, in cells. */
	constexpr int32 IslandPitchCells = 4;

	/** IslandsPerRow^2 separate walkable squares of 3 x 3 cells with one empty cell between them, from the origin towards +X/+Y. */
	FCustomNavGeometryChunk MakeIslandGrid(int32 IslandsPerRow, double CellSize)
	{
		const double Pitch = IslandPitchCells * CellSize;
		// Edges inside cells, so each square covers exactly three cells per axis and the fourth stays empty.
		const double Inset = 0.25 * CellSize;
		const double Size = 2.5 * CellSize;
		FCustomNavGeometryChunk Chunk;
		Chunk.Key = FCustomNavSourceKey(TEXT("Test"), 1, 1);
		Chunk.Revision = 1;
		Chunk.Vertices.Reserve(IslandsPerRow * IslandsPerRow * 4);
		Chunk.Indices.Reserve(IslandsPerRow * IslandsPerRow * 6);
		for (int32 Row = 0; Row < IslandsPerRow; ++Row)
		{
			for (int32 Column = 0; Column < IslandsPerRow; ++Column)
			{
				const double X = Column * Pitch + Inset;
				const double Y = Row * Pitch + Inset;
				const int32 Base = Chunk.Vertices.Num();
				Chunk.Vertices.Add(FVector(X, Y, 0.0));
				Chunk.Vertices.Add(FVector(X + Size, Y, 0.0));
				Chunk.Vertices.Add(FVector(X + Size, Y + Size, 0.0));
				Chunk.Vertices.Add(FVector(X, Y + Size, 0.0));
				Chunk.Indices.Append({Base, Base + 1, Base + 2, Base, Base + 2, Base + 3});
			}
		}
		return Chunk;
	}

	/** Distance between neighbouring strips of MakeStripFloor, in cells. */
	constexpr int32 StripPitchCells = 16;
	/** Width of one strip of MakeStripFloor, in cells; the cells between two strips hold no span at all. */
	constexpr int32 StripWidthCells = 12;

	/** Walkable strips along X across the square of HalfSize, StripPitchCells apart from -HalfSize towards +Y. */
	FCustomNavGeometryChunk MakeStripFloor(double HalfSize, double CellSize)
	{
		const double Pitch = StripPitchCells * CellSize;
		// Edges inside cells, so each strip covers exactly StripWidthCells cells across and the rest stay empty.
		const double Inset = 0.25 * CellSize;
		const double Width = (StripWidthCells - 0.5) * CellSize;
		const int32 NumStrips = FMath::FloorToInt32(2.0 * HalfSize / Pitch);
		FCustomNavGeometryChunk Chunk;
		Chunk.Key = FCustomNavSourceKey(TEXT("Test"), 1, 1);
		Chunk.Revision = 1;
		Chunk.Vertices.Reserve(NumStrips * 4);
		Chunk.Indices.Reserve(NumStrips * 6);
		for (int32 Strip = 0; Strip < NumStrips; ++Strip)
		{
			const double Y = -HalfSize + Strip * Pitch + Inset;
			const int32 Base = Chunk.Vertices.Num();
			Chunk.Vertices.Add(FVector(-HalfSize, Y, 0.0));
			Chunk.Vertices.Add(FVector(HalfSize, Y, 0.0));
			Chunk.Vertices.Add(FVector(HalfSize, Y + Width, 0.0));
			Chunk.Vertices.Add(FVector(-HalfSize, Y + Width, 0.0));
			Chunk.Indices.Append({Base, Base + 1, Base + 2, Base, Base + 2, Base + 3});
		}
		return Chunk;
	}

	/** Obstacle-only solid (bSolidTop) over a convex footprint. */
	FCustomNavSolidVolume MakeSolidTop(const TArray<FVector2D>& Footprint, double MinZ, double MaxZ)
	{
		FCustomNavSolidVolume Volume;
		Volume.Footprint = Footprint;
		Volume.MinZ = MinZ;
		Volume.MaxZ = MaxZ;
		Volume.bSolidTop = true;
		return Volume;
	}

	FCustomNavBuildToken MakeToken()
	{
		FCustomNavBuildToken Token;
		Token.WorldLifetimeId = 1;
		Token.Key = FCustomNavRegionKey(TEXT("Test"));
		Token.DesiredRevision = 1;
		Token.RequestId = 1;
		return Token;
	}

	/** Snapshot + build in one call (worker logic run synchronously). */
	FCustomNavBuildResult BuildChunks(const TArray<FCustomNavGeometryChunk>& Chunks, const FBox& Bounds, const FCustomNavBuildSettings& Settings = FCustomNavBuildSettings(),
	                                  const FCustomNavCancellation* Cancellation = nullptr)
	{
		FCustomNavBuildSnapshot Snapshot;
		FCustomNavDiagnostics Diagnostics;
		const ECustomNavBuildStatus Status = CustomNavigation::BuildSnapshot(MakeToken(), Bounds, Settings, Chunks, Snapshot, Diagnostics);
		if (Status != ECustomNavBuildStatus::Success)
		{
			FCustomNavBuildResult Result;
			Result.Status = Status;
			Result.Diagnostics = Diagnostics;
			return Result;
		}
		return FCustomNavRecastBuilder::Build(Snapshot, Cancellation);
	}

	ECustomNavBuildStatus Snapshot(const TArray<FCustomNavGeometryChunk>& Chunks, FCustomNavDiagnostics& OutDiagnostics,
	                               const FBox& Bounds = TestBounds(), const FCustomNavBuildSettings& Settings = FCustomNavBuildSettings())
	{
		FCustomNavBuildSnapshot Out;
		return CustomNavigation::BuildSnapshot(MakeToken(), Bounds, Settings, Chunks, Out, OutDiagnostics);
	}

	/** Hardcoded provider that runs a test callback at the start of every collection (re-entry tests). */
	class FCallbackProvider : public FCustomNavHardcodedGeometryProvider
	{
	public:
		FCallbackProvider()
			: FCustomNavHardcodedGeometryProvider(TEXT("Callback"))
		{
		}

		TFunction<void()> OnCollect;
		TFunction<void(const FVector&)> OnShift;
		int32 CollectCount = 0;
		FBox LastCollectBounds = FBox(ForceInit);

		virtual ECustomNavCollectStatus CollectGeometry(const FCustomNavGeometryRequest& Request, FCustomNavGeometryCollector& Collector,
		                                                FCustomNavDiagnostics& Diagnostics) override
		{
			++CollectCount;
			LastCollectBounds = Request.WorldBounds;
			if (OnCollect)
			{
				OnCollect();
			}
			return FCustomNavHardcodedGeometryProvider::CollectGeometry(Request, Collector, Diagnostics);
		}

		virtual void ApplyWorldOriginShift(const FVector& Offset) override
		{
			FCustomNavHardcodedGeometryProvider::ApplyWorldOriginShift(Offset);
			if (OnShift)
			{
				OnShift(Offset);
			}
		}
	};

	/** Bounding box of a mesh's polygon vertices. */
	FBox MeshBounds(const FCustomNavRegionMesh& Mesh)
	{
		FBox Box(ForceInit);
		for (const FVector& V : Mesh.PolyVertices)
		{
			Box += V;
		}
		return Box;
	}

	/** Executor that only queues work; the test decides when it runs. Results land in the subsystem's completion queue. */
	struct FManualQueue
	{
		TArray<TUniqueFunction<void()>> Workers;

		int32 RunWorkers()
		{
			int32 Count = 0;
			while (Workers.Num() > 0)
			{
				TUniqueFunction<void()> Work = MoveTemp(Workers[0]);
				Workers.RemoveAt(0);
				Work();
				++Count;
			}
			return Count;
		}
	};

	TSharedRef<FCustomNavBuildExecutor, ESPMode::ThreadSafe> MakeManualExecutor(const TSharedRef<FManualQueue>& Queue)
	{
		TSharedRef<FCustomNavBuildExecutor, ESPMode::ThreadSafe> Executor = MakeShared<FCustomNavBuildExecutor, ESPMode::ThreadSafe>();
		Executor->LaunchWorker = [Queue](TUniqueFunction<void()>&& Work) { Queue->Workers.Add(MoveTemp(Work)); };
		return Executor;
	}

	/** Test world with the subsystem in manual mode. */
	struct FCoordinatorEnv
	{
		FTestWorldWrapper World;
		UCustomNavigationWorldSubsystem* Subsystem = nullptr;
		TSharedRef<FManualQueue> Queue = MakeShared<FManualQueue>();
		TSharedPtr<FCustomNavHardcodedGeometryProvider> Provider;
		/** Fake clock, starts at 0 and moves only when the test sets it. */
		TSharedRef<double> Time = MakeShared<double>(0.0);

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
			Subsystem->SetAutoScheduleForTesting(false);
			Subsystem->SetBuildExecutorForTesting(MakeManualExecutor(Queue));
			// Deterministic scheduling: no debounce, frozen clock, so a dirty region is due at once and never starves.
			Subsystem->SetClockForTesting([Time = Time]() { return *Time; });
			FCustomNavSchedulingPolicy Policy;
			Policy.DebounceSeconds = 0.0;
			Subsystem->SetSchedulingPolicy(Policy);
			Provider = MakeShared<FCustomNavHardcodedGeometryProvider>();
			Provider->AddPlane(FVector::ZeroVector, FVector2D(800.0));
			Subsystem->RegisterGeometryProvider(Provider.ToSharedRef());
			return true;
		}

		FCustomNavRegionRequest MakeRequest(FName Id = TEXT("Region")) const
		{
			FCustomNavRegionRequest Request;
			Request.Key = FCustomNavRegionKey(Id, TEXT("Default"));
			Request.WorldBounds = TestBounds();
			return Request;
		}

		/** Runs queued jobs, then applies their results on the game thread. */
		void RunAll()
		{
			Queue->RunWorkers();
			Subsystem->ProcessCompletedBuilds();
		}
	};
}

// ---------------------------------------------------------------------------------------------------------------------
// Coordinates and winding
// ---------------------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavCoordinatesTest, "CustomNavigation.Build.Coordinates", CustomNavigationTests::Flags)

bool FCustomNavCoordinatesTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationTests;
	const FVector Origin(100000.25, -50000.5, 300.0);
	const FVector World(100123.5, -49900.25, 512.0);
	const FVector3f Recast = CustomNavigation::WorldToRecast(World, Origin);
	TestEqual(TEXT("Recast x = UE X - origin"), Recast.X, 123.25f);
	TestEqual(TEXT("Recast y = UE Z - origin (up)"), Recast.Y, 212.f);
	TestEqual(TEXT("Recast z = UE Y - origin"), Recast.Z, 100.25f);
	TestTrue(TEXT("Round trip"), CustomNavigation::RecastToWorld(Recast, Origin).Equals(World, 1e-3));

	// An upward UE triangle must face up (+Y) in Recast after the rewind, as rcClearUnwalkableTriangles computes it.
	FCustomNavBuildSnapshot Snapshot;
	FCustomNavDiagnostics Diagnostics;
	TArray<FCustomNavGeometryChunk> Chunks{MakePlaneChunk(500.0)};
	const ECustomNavBuildStatus Status = CustomNavigation::BuildSnapshot(MakeToken(), TestBounds(), FCustomNavBuildSettings(), Chunks, Snapshot, Diagnostics);
	if (!TestEqual(TEXT("Snapshot ok"), Status, ECustomNavBuildStatus::Success))
	{
		return false;
	}
	for (int32 Tri = 0; Tri < Snapshot.NumTriangles(); ++Tri)
	{
		auto V = [&](int32 Corner)
		{
			const int32 I = Snapshot.Indices[Tri * 3 + Corner];
			return FVector3f(Snapshot.Vertices[I * 3], Snapshot.Vertices[I * 3 + 1], Snapshot.Vertices[I * 3 + 2]);
		};
		const FVector3f Normal = FVector3f::CrossProduct(V(1) - V(0), V(2) - V(0));
		TestTrue(FString::Printf(TEXT("Triangle %d faces +Y in Recast"), Tri), Normal.Y > 0.f);
	}
	TestEqual(TEXT("Default area"), Snapshot.TriangleAreas[0], CustomNavigation::Area::Walkable);
	TestTrue(TEXT("Recast bounds ordered"), Snapshot.RecastBoundsMin.X < Snapshot.RecastBoundsMax.X && Snapshot.RecastBoundsMin.Y < Snapshot.RecastBoundsMax.Y);

	// A solid far taller than the region with wide, flat cells: the vertical clip margin follows CellHeight, not the
	// larger CellSize, so the prism stays within a few height cells of the region.
	{
		constexpr float WideCellSize = 1000.f;
		constexpr float FlatCellHeight = 1.f;
		constexpr double SolidHalfHeight = 1.0e6;
		constexpr double SolidHalfSize = 100.0;
		constexpr float MarginCells = 4.f;
		constexpr float Tolerance = 0.01f;
		FCustomNavBuildSettings FlatSettings;
		FlatSettings.CellSize = WideCellSize;
		FlatSettings.CellHeight = FlatCellHeight;
		FlatSettings.DetailSampleDistance = 0.f; // the default is below 0.9 * CellSize, which validation rejects
		FCustomNavGeometryChunk SolidChunk = MakePlaneChunk(500.0);
		FCustomNavSolidVolume Solid;
		Solid.Footprint = {FVector2D(-SolidHalfSize, -SolidHalfSize), FVector2D(SolidHalfSize, -SolidHalfSize),
		                   FVector2D(SolidHalfSize, SolidHalfSize), FVector2D(-SolidHalfSize, SolidHalfSize)};
		Solid.MinZ = -SolidHalfHeight;
		Solid.MaxZ = SolidHalfHeight;
		SolidChunk.SolidVolumes.Add(Solid);
		FCustomNavBuildSnapshot FlatSnapshot;
		FCustomNavDiagnostics FlatDiagnostics;
		const ECustomNavBuildStatus FlatStatus =
			CustomNavigation::BuildSnapshot(MakeToken(), TestBounds(), FlatSettings, {SolidChunk}, FlatSnapshot, FlatDiagnostics);
		if (TestEqual(FString::Printf(TEXT("Flat-cell snapshot ok\n%s"), *FlatDiagnostics.ToString()), FlatStatus, ECustomNavBuildStatus::Success)
			&& TestEqual(TEXT("Tall solid kept"), FlatSnapshot.SolidVolumes.Num(), 1))
		{
			const FCustomNavSnapshotVolume& Clipped = FlatSnapshot.SolidVolumes[0];
			const float MaxAllowedY = FlatSnapshot.RecastBoundsMax.Y + MarginCells * FlatCellHeight + Tolerance;
			const float MinAllowedY = FlatSnapshot.RecastBoundsMin.Y - MarginCells * FlatCellHeight - Tolerance;
			TestTrue(FString::Printf(TEXT("Solid top clipped to a few height cells (%f <= %f)"), Clipped.MaxY, MaxAllowedY),
				Clipped.MaxY <= MaxAllowedY);
			TestTrue(FString::Printf(TEXT("Solid bottom clipped to a few height cells (%f >= %f)"), Clipped.MinY, MinAllowedY),
				Clipped.MinY >= MinAllowedY);
			TestEqual(TEXT("Footprint inside the region is kept"), Clipped.NumFootprintVertices(), Solid.Footprint.Num());
		}
	}

	// A floor far longer than the region: its triangles are clipped before Recast, whose rasterizer turns triangle
	// bounds into grid indices with unchecked casts.
	{
		constexpr double LongHalfLength = 3.0e9;
		constexpr double LongHalfWidth = 500.0;
		constexpr float MarginCells = 4.f;
		constexpr float Tolerance = 0.01f;
		const FCustomNavBuildSettings LongSettings;
		FCustomNavGeometryChunk LongChunk = MakePlaneChunk(LongHalfWidth);
		for (FVector& Vertex : LongChunk.Vertices)
		{
			Vertex.Y = FMath::Sign(Vertex.Y) * LongHalfLength;
		}
		FCustomNavBuildSnapshot LongSnapshot;
		FCustomNavDiagnostics LongDiagnostics;
		const ECustomNavBuildStatus LongStatus =
			CustomNavigation::BuildSnapshot(MakeToken(), TestBounds(), LongSettings, {LongChunk}, LongSnapshot, LongDiagnostics);
		if (TestEqual(FString::Printf(TEXT("Long floor snapshot ok\n%s"), *LongDiagnostics.ToString()), LongStatus, ECustomNavBuildStatus::Success))
		{
			const FVector3f Margin(MarginCells * LongSettings.CellSize + Tolerance, MarginCells * LongSettings.CellHeight + Tolerance,
				MarginCells * LongSettings.CellSize + Tolerance);
			const FBox3f Allowed(LongSnapshot.RecastBoundsMin - Margin, LongSnapshot.RecastBoundsMax + Margin);
			int32 NumOutside = 0;
			for (int32 Vertex = 0; Vertex < LongSnapshot.NumVertices(); ++Vertex)
			{
				const FVector3f Point(LongSnapshot.Vertices[Vertex * 3], LongSnapshot.Vertices[Vertex * 3 + 1], LongSnapshot.Vertices[Vertex * 3 + 2]);
				NumOutside += Allowed.IsInsideOrOn(Point) ? 0 : 1;
			}
			TestEqual(TEXT("Every snapshot vertex lies within a few cells of the region"), NumOutside, 0);
			TestTrue(TEXT("Clipped floor keeps its triangles"), LongSnapshot.NumTriangles() >= LongChunk.Indices.Num() / 3);
		}
		const FCustomNavBuildResult LongResult = BuildChunks({LongChunk}, TestBounds(), LongSettings);
		TestEqual(FString::Printf(TEXT("Long floor builds\n%s"), *LongResult.Diagnostics.ToString()), LongResult.Status, ECustomNavBuildStatus::Success);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Snapshot validation
// ---------------------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavValidationTest, "CustomNavigation.Build.Validation", CustomNavigationTests::Flags)

bool FCustomNavValidationTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationTests;
	auto ExpectInvalid = [this](const TCHAR* Name, const TArray<FCustomNavGeometryChunk>& Chunks, ECustomNavDiagnosticCode Code,
	                            const FBox& Bounds = TestBounds(), const FCustomNavBuildSettings& Settings = FCustomNavBuildSettings())
	{
		FCustomNavDiagnostics Diagnostics;
		const ECustomNavBuildStatus Status = Snapshot(Chunks, Diagnostics, Bounds, Settings);
		TestEqual(FString::Printf(TEXT("%s: status"), Name), Status, ECustomNavBuildStatus::InvalidInput);
		TestTrue(FString::Printf(TEXT("%s: code %s in\n%s"), Name, *UEnum::GetValueAsString(Code), *Diagnostics.ToString()), Diagnostics.Contains(Code));
	};

	{
		FCustomNavGeometryChunk Chunk = MakePlaneChunk(500.0);
		Chunk.Vertices[2].Z = NAN;
		ExpectInvalid(TEXT("NaN vertex"), {Chunk}, ECustomNavDiagnosticCode::NonFiniteVertex);
	}
	{
		FCustomNavGeometryChunk Chunk = MakePlaneChunk(500.0);
		Chunk.Indices[4] = 7;
		ExpectInvalid(TEXT("Index out of range"), {Chunk}, ECustomNavDiagnosticCode::IndexOutOfRange);
		Chunk.Indices[4] = -1;
		ExpectInvalid(TEXT("Negative index"), {Chunk}, ECustomNavDiagnosticCode::IndexOutOfRange);
	}
	{
		FCustomNavGeometryChunk Chunk = MakePlaneChunk(500.0);
		Chunk.Indices.Pop();
		ExpectInvalid(TEXT("Index count"), {Chunk}, ECustomNavDiagnosticCode::BadIndexCount);
	}
	{
		FCustomNavGeometryChunk Chunk = MakePlaneChunk(500.0);
		Chunk.TriangleAreas = {CustomNavigation::Area::Walkable};
		ExpectInvalid(TEXT("Area count"), {Chunk}, ECustomNavDiagnosticCode::BadAreaCount);
		Chunk.TriangleAreas = {CustomNavigation::Area::Walkable, 64};
		ExpectInvalid(TEXT("Area id"), {Chunk}, ECustomNavDiagnosticCode::InvalidAreaId);
	}
	ExpectInvalid(TEXT("Uninitialized bounds"), {MakePlaneChunk(500.0)}, ECustomNavDiagnosticCode::InvalidBounds, FBox(ForceInit));
	ExpectInvalid(TEXT("Flat bounds"), {MakePlaneChunk(500.0)}, ECustomNavDiagnosticCode::InvalidBounds, FBox(FVector(-100, -100, 0), FVector(100, 100, 0)));
	{
		FCustomNavBuildSettings Settings;
		Settings.AgentHeight = 2.f * Settings.CellHeight;
		ExpectInvalid(TEXT("Agent height"), {MakePlaneChunk(500.0)}, ECustomNavDiagnosticCode::InvalidSettings, TestBounds(), Settings);
		Settings = FCustomNavBuildSettings();
		Settings.CellSize = 0.f;
		ExpectInvalid(TEXT("Cell size"), {MakePlaneChunk(500.0)}, ECustomNavDiagnosticCode::InvalidSettings, TestBounds(), Settings);
		Settings = FCustomNavBuildSettings();
		Settings.MaxVertsPerPoly = 7;
		ExpectInvalid(TEXT("Verts per poly"), {MakePlaneChunk(500.0)}, ECustomNavDiagnosticCode::InvalidSettings, TestBounds(), Settings);
		Settings = FCustomNavBuildSettings();
		Settings.MaxGridCells = 100;
		ExpectInvalid(TEXT("Grid limit"), {MakePlaneChunk(500.0)}, ECustomNavDiagnosticCode::GridTooLarge, TestBounds(), Settings);
		Settings = FCustomNavBuildSettings();
		Settings.MaxInputTriangles = 1;
		ExpectInvalid(TEXT("Triangle limit"), {MakePlaneChunk(500.0)}, ECustomNavDiagnosticCode::TooManyTriangles, TestBounds(), Settings);
		Settings = FCustomNavBuildSettings();
		Settings.MaxInputVertices = 3;
		ExpectInvalid(TEXT("Vertex limit"), {MakePlaneChunk(500.0)}, ECustomNavDiagnosticCode::TooManyVertices, TestBounds(), Settings);
	}
	{
		FCustomNavDiagnostics Diagnostics;
		TestEqual(TEXT("No chunks -> NoGeometry"), Snapshot({}, Diagnostics), ECustomNavBuildStatus::NoGeometry);
		TestTrue(TEXT("NoGeometry diagnostic"), Diagnostics.Contains(ECustomNavDiagnosticCode::NoGeometry));
	}
	{
		// One degenerate triangle among good ones: dropped with a warning, the rest is kept.
		FCustomNavGeometryChunk Chunk = MakePlaneChunk(500.0);
		Chunk.Indices.Append({1, 1, 2});
		FCustomNavDiagnostics Diagnostics;
		FCustomNavBuildSnapshot Out;
		const ECustomNavBuildStatus Status = CustomNavigation::BuildSnapshot(MakeToken(), TestBounds(), FCustomNavBuildSettings(), {Chunk}, Out, Diagnostics);
		TestEqual(TEXT("Degenerate: still success"), Status, ECustomNavBuildStatus::Success);
		TestEqual(TEXT("Degenerate: dropped"), Out.NumTriangles(), 2);
		TestTrue(TEXT("Degenerate: warning"), Diagnostics.Contains(ECustomNavDiagnosticCode::DegenerateTriangleDropped));
		TestFalse(TEXT("Degenerate: no error"), Diagnostics.HasErrors());
	}
	{
		FCustomNavGeometryChunk Chunk;
		Chunk.Key = FCustomNavSourceKey(TEXT("Test"), 2);
		Chunk.Vertices = {FVector(0, 0, 0), FVector(100, 0, 0), FVector(200, 0, 0)};
		Chunk.Indices = {0, 1, 2};
		FCustomNavDiagnostics Diagnostics;
		TestEqual(TEXT("Only collinear triangles -> NoGeometry"), Snapshot({Chunk}, Diagnostics), ECustomNavBuildStatus::NoGeometry);
	}
	{
		// Diagnostics stay bounded for huge broken input.
		FCustomNavGeometryChunk Chunk = MakePlaneChunk(500.0);
		for (int32 i = 0; i < 1000; ++i)
		{
			Chunk.Indices.Append({0, 1, 99});
		}
		FCustomNavDiagnostics Diagnostics;
		Snapshot({Chunk}, Diagnostics);
		TestTrue(TEXT("Bounded entries"), Diagnostics.Entries.Num() <= FCustomNavDiagnostics::MaxEntries);
		TestTrue(TEXT("Dropped are counted"), Diagnostics.DroppedCount > 0 && Diagnostics.ErrorCount >= 1000);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Collector duplicate handling
// ---------------------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavCollectorTest, "CustomNavigation.Build.Collector", CustomNavigationTests::Flags)

bool FCustomNavCollectorTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationTests;
	const FCustomNavSourceKey Key(TEXT("Shared"), 42);
	const FBox SmallBox(FVector(0, 0, 0), FVector(100, 100, 100));
	const FBox BigBox(FVector(0, 0, 0), FVector(200, 200, 100));
	{
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		Collector.SetCurrentProvider(TEXT("A"), 0);
		TestTrue(TEXT("First add"), Collector.AddBox(Key, 1, SmallBox));
		Collector.SetCurrentProvider(TEXT("B"), 0);
		TestTrue(TEXT("Identical duplicate accepted"), Collector.AddBox(Key, 1, SmallBox));
		TestEqual(TEXT("Kept once"), Collector.GetChunks().Num(), 1);
		TestTrue(TEXT("Duplicate reported"), Diagnostics.Contains(ECustomNavDiagnosticCode::DuplicateSourceSkipped));
		TestFalse(TEXT("No conflict"), Collector.HasConflict());
	}
	{
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		Collector.SetCurrentProvider(TEXT("Low"), 0);
		Collector.AddBox(Key, 1, SmallBox);
		Collector.SetCurrentProvider(TEXT("High"), 10);
		TestTrue(TEXT("Higher priority replaces"), Collector.AddBox(Key, 2, BigBox));
		TestEqual(TEXT("Still one chunk"), Collector.GetChunks().Num(), 1);
		TestEqual(TEXT("High wins"), Collector.GetChunks()[0].ProviderName, FString(TEXT("High")));
		Collector.SetCurrentProvider(TEXT("Lower"), 5);
		TestTrue(TEXT("Lower priority ignored"), Collector.AddBox(Key, 3, SmallBox));
		TestEqual(TEXT("High still wins"), Collector.GetChunks()[0].ProviderName, FString(TEXT("High")));
		TestFalse(TEXT("No conflict"), Collector.HasConflict());
	}
	{
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		Collector.SetCurrentProvider(TEXT("A"), 0);
		Collector.AddBox(Key, 1, SmallBox);
		Collector.SetCurrentProvider(TEXT("B"), 0);
		TestFalse(TEXT("Same priority different payload fails"), Collector.AddBox(Key, 2, BigBox));
		TestTrue(TEXT("Conflict flagged"), Collector.HasConflict());
		TestTrue(TEXT("Conflict reported"), Diagnostics.Contains(ECustomNavDiagnosticCode::SourceConflict));
	}
	{
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		const TArray<FVector> Verts{FVector::ZeroVector, FVector::XAxisVector, FVector::YAxisVector};
		const TArray<int32> BadIndices{0, 1};
		TestFalse(TEXT("Malformed chunk rejected"), Collector.AddChunk(FCustomNavSourceKey(TEXT("X"), 1), 1, Verts, BadIndices));
		TestTrue(TEXT("Malformed reported"), Diagnostics.HasErrors());
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Recast limits: erosion radius, agent height, grid size and zero detail sampling
// ---------------------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavLimitsTest, "CustomNavigation.Build.Limits", CustomNavigationTests::Flags)

bool FCustomNavLimitsTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationTests;
	const double HalfSize = 800.0;

	// Erosion distance is stored doubled in a byte: 127 cells is the largest radius Recast can honour.
	{
		FCustomNavBuildSettings Settings;
		Settings.CellSize = 4.f;
		Settings.AgentRadius = 127.f * Settings.CellSize;
		FCustomNavDiagnostics Diagnostics;
		TestEqual(FString::Printf(TEXT("127 cells accepted\n%s"), *Diagnostics.ToString()),
		          Snapshot({MakePlaneChunk(HalfSize)}, Diagnostics, TestBounds(), Settings), ECustomNavBuildStatus::Success);

		const FCustomNavBuildResult Result = BuildChunks({MakePlaneChunk(HalfSize)}, TestBounds(), Settings);
		if (TestEqual(FString::Printf(TEXT("127 cells builds\n%s"), *Result.Diagnostics.ToString()), Result.Status, ECustomNavBuildStatus::Success)
			&& TestTrue(TEXT("127 cells mesh"), Result.Mesh.IsValid()))
		{
			// Real clearance: the plane shrinks by the radius on every side.
			const double Expected = FMath::Square(2.0 * (HalfSize - Settings.AgentRadius));
			const double Area = Result.Mesh->ComputeProjectedArea();
			TestTrue(FString::Printf(TEXT("127 cells eroded: area %.0f close to %.0f"), Area, Expected), FMath::Abs(Area - Expected) < Expected * 0.1);
		}

		Settings.AgentRadius = 128.f * Settings.CellSize;
		Diagnostics = FCustomNavDiagnostics();
		TestEqual(TEXT("128 cells rejected"), Snapshot({MakePlaneChunk(HalfSize)}, Diagnostics, TestBounds(), Settings), ECustomNavBuildStatus::InvalidInput);
		TestTrue(FString::Printf(TEXT("128 cells: InvalidSettings\n%s"), *Diagnostics.ToString()), Diagnostics.Contains(ECustomNavDiagnosticCode::InvalidSettings));

		Settings.AgentRadius = 127.5f * Settings.CellSize; // rounds up to 128
		Diagnostics = FCustomNavDiagnostics();
		TestEqual(TEXT("127.5 cells rejected"), Snapshot({MakePlaneChunk(HalfSize)}, Diagnostics, TestBounds(), Settings), ECustomNavBuildStatus::InvalidInput);
	}

	// Polygon coordinates are 16-bit: an axis wider than 65535 cells is rejected even when the cell count fits the budget.
	{
		FCustomNavBuildSettings Settings;
		Settings.CellSize = 1.f;
		const FBox Wide(FVector(-35000.0, -50.0, -100.0), FVector(35000.0, 50.0, 100.0)); // 70000 x 100 cells
		TestTrue(TEXT("Wide grid fits the cell budget"), 70000ll * 100ll <= Settings.MaxGridCells);
		FCustomNavDiagnostics Diagnostics;
		TestEqual(TEXT("Wide axis rejected"), Snapshot({MakePlaneChunk(HalfSize)}, Diagnostics, Wide, Settings), ECustomNavBuildStatus::InvalidInput);
		TestTrue(FString::Printf(TEXT("Wide axis: GridTooLarge\n%s"), *Diagnostics.ToString()), Diagnostics.Contains(ECustomNavDiagnosticCode::GridTooLarge));

		const FBox Deep(FVector(-50.0, -35000.0, -100.0), FVector(50.0, 35000.0, 100.0));
		Diagnostics = FCustomNavDiagnostics();
		TestEqual(TEXT("Deep axis rejected"), Snapshot({MakePlaneChunk(HalfSize)}, Diagnostics, Deep, Settings), ECustomNavBuildStatus::InvalidInput);

		const FBox AtLimit(FVector(-32767.0, -50.0, -100.0), FVector(32768.0, 50.0, 100.0)); // 65535 cells
		Diagnostics = FCustomNavDiagnostics();
		TestEqual(FString::Printf(TEXT("65535 cells accepted\n%s"), *Diagnostics.ToString()),
		          Snapshot({MakePlaneChunk(HalfSize)}, Diagnostics, AtLimit, Settings), ECustomNavBuildStatus::Success);

		// 65535.499 cells: validation (double) rounds to 65535, but the float Recast bounds are +-32767.75 and
		// rcCalcGridSize rounds to 65536. The worker must reject the grid it would actually build.
		const FBox RoundsUp(FVector(-32767.7495, -50.0, -100.0), FVector(32767.7495, 50.0, 100.0));
		FCustomNavBuildSnapshot RoundsUpSnapshot;
		Diagnostics = FCustomNavDiagnostics();
		TestEqual(FString::Printf(TEXT("65535.499 cells pass validation\n%s"), *Diagnostics.ToString()),
		          CustomNavigation::BuildSnapshot(MakeToken(), RoundsUp, Settings, {MakePlaneChunk(HalfSize)}, RoundsUpSnapshot, Diagnostics),
		          ECustomNavBuildStatus::Success);
		const FCustomNavBuildResult RoundsUpResult = FCustomNavRecastBuilder::Build(RoundsUpSnapshot);
		TestEqual(TEXT("Worker rejects the rounded-up axis"), RoundsUpResult.Status, ECustomNavBuildStatus::InvalidInput);
		TestTrue(FString::Printf(TEXT("Worker: GridTooLarge\n%s"), *RoundsUpResult.Diagnostics.ToString()),
		         RoundsUpResult.Diagnostics.Contains(ECustomNavDiagnosticCode::GridTooLarge));
	}

	// Recast addresses grid columns with a signed 32-bit index: the total is limited even when both axes and the budget fit.
	{
		FCustomNavBuildSettings Settings;
		Settings.CellSize = 1.f;
		Settings.MaxGridCells = MAX_int64;
		const FBox AtLimit(FVector(0.0, 0.0, -100.0), FVector(65535.0, 32768.0, 100.0)); // 2147450880 cells
		FCustomNavDiagnostics Diagnostics;
		const ECustomNavBuildStatus AtLimitStatus = Snapshot({MakePlaneChunk(HalfSize)}, Diagnostics, AtLimit, Settings);
		TestEqual(FString::Printf(TEXT("65535 x 32768 cells accepted\n%s"), *Diagnostics.ToString()), AtLimitStatus, ECustomNavBuildStatus::Success);

		const FBox OverLimit(FVector(0.0, 0.0, -100.0), FVector(65535.0, 32769.0, 100.0)); // 2147516415 cells
		Diagnostics = FCustomNavDiagnostics();
		TestEqual(TEXT("65535 x 32769 cells rejected"), Snapshot({MakePlaneChunk(HalfSize)}, Diagnostics, OverLimit, Settings), ECustomNavBuildStatus::InvalidInput);
		TestTrue(FString::Printf(TEXT("65535 x 32769 cells: GridTooLarge\n%s"), *Diagnostics.ToString()), Diagnostics.Contains(ECustomNavDiagnosticCode::GridTooLarge));
	}

	// Compact spans store the free space above them in a byte: 255 cells is the tallest agent whose spans still connect.
	{
		FCustomNavBuildSettings Settings;
		Settings.CellHeight = 1.f;
		Settings.AgentHeight = 255.f * Settings.CellHeight;
		const FCustomNavBuildResult Result = BuildChunks({MakePlaneChunk(HalfSize)}, TestBounds(), Settings);
		if (TestEqual(FString::Printf(TEXT("255 cells builds\n%s"), *Result.Diagnostics.ToString()), Result.Status, ECustomNavBuildStatus::Success)
			&& TestTrue(TEXT("255 cells mesh"), Result.Mesh.IsValid()))
		{
			// Unconnected spans would all erode away; connected ones lose only the agent radius.
			const double Expected = FMath::Square(2.0 * (HalfSize - Settings.AgentRadius));
			const double Area = Result.Mesh->ComputeProjectedArea();
			TestTrue(FString::Printf(TEXT("255 cells connected: area %.0f close to %.0f"), Area, Expected), FMath::Abs(Area - Expected) < Expected * 0.1);
		}

		// A snapshot that bypassed validation must not reach Recast and come back as an empty mesh.
		FCustomNavBuildSnapshot TallSnapshot;
		FCustomNavDiagnostics Diagnostics;
		const ECustomNavBuildStatus TallStatus = CustomNavigation::BuildSnapshot(MakeToken(), TestBounds(), Settings, {MakePlaneChunk(HalfSize)}, TallSnapshot, Diagnostics);
		TestEqual(FString::Printf(TEXT("255 cells snapshot\n%s"), *Diagnostics.ToString()), TallStatus, ECustomNavBuildStatus::Success);
		TallSnapshot.Settings.AgentHeight = 300.f * Settings.CellHeight;
		const FCustomNavBuildResult TallResult = FCustomNavRecastBuilder::Build(TallSnapshot);
		TestEqual(TEXT("Worker rejects 300 cells"), TallResult.Status, ECustomNavBuildStatus::InvalidInput);
		TestTrue(FString::Printf(TEXT("Worker: InvalidSettings\n%s"), *TallResult.Diagnostics.ToString()),
		         TallResult.Diagnostics.Contains(ECustomNavDiagnosticCode::InvalidSettings));

		Settings.AgentHeight = 256.f * Settings.CellHeight;
		Diagnostics = FCustomNavDiagnostics();
		TestEqual(TEXT("256 cells rejected"), Snapshot({MakePlaneChunk(HalfSize)}, Diagnostics, TestBounds(), Settings), ECustomNavBuildStatus::InvalidInput);
		TestTrue(FString::Printf(TEXT("256 cells: InvalidSettings\n%s"), *Diagnostics.ToString()), Diagnostics.Contains(ECustomNavDiagnosticCode::InvalidSettings));

		Settings.AgentHeight = 255.5f * Settings.CellHeight; // rounds up to 256
		Diagnostics = FCustomNavDiagnostics();
		TestEqual(TEXT("255.5 cells rejected"), Snapshot({MakePlaneChunk(HalfSize)}, Diagnostics, TestBounds(), Settings), ECustomNavBuildStatus::InvalidInput);
	}

	// DetailSampleDistance = 0 disables sampling; the detail mesh is then the polygon triangulated as is.
	{
		FCustomNavBuildSettings Settings;
		Settings.DetailSampleDistance = 0.f;
		const FCustomNavBuildResult Result = BuildChunks({MakePlaneChunk(HalfSize)}, TestBounds(), Settings);
		if (TestEqual(FString::Printf(TEXT("Zero sampling builds\n%s"), *Result.Diagnostics.ToString()), Result.Status, ECustomNavBuildStatus::Success)
			&& TestTrue(TEXT("Zero sampling mesh"), Result.Mesh.IsValid()))
		{
			const FCustomNavRegionMesh& Mesh = *Result.Mesh;
			TestTrue(TEXT("Zero sampling: detail triangles"), Mesh.DetailTriangles.Num() > 0 && Mesh.DetailTriangles.Num() == Mesh.DetailTrianglePolys.Num() * 3);
			TestTrue(TEXT("Zero sampling: at least one triangle per polygon"), Mesh.DetailTrianglePolys.Num() >= Mesh.NumPolygons());
		}
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Recast capacity: walkable spans per build and per column, watershed regions
// ---------------------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavCapacityTest, "CustomNavigation.Build.Capacity", CustomNavigationTests::Flags)

bool FCustomNavCapacityTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationTests;

	// Neighbour links store a layer index in 6 bits and reserve 63 for "not connected": 63 stacked walkable spans at most.
	{
		FCustomNavBuildSettings Settings;
		Settings.AgentHeight = 3.f * Settings.CellHeight;
		Settings.AgentMaxClimb = Settings.CellHeight;
		const double FloorHalfSize = 250.0;
		const double Spacing = 50.0;
		const FBox Tower(FVector(-300.0, -300.0, -100.0), FVector(300.0, 300.0, (CustomNavigation::MaxColumnSpans + 2) * Spacing));

		const FCustomNavBuildResult Result = BuildChunks(MakeFloorStack(CustomNavigation::MaxColumnSpans, FloorHalfSize, Spacing), Tower, Settings);
		if (TestEqual(FString::Printf(TEXT("63 floors build\n%s"), *Result.Diagnostics.ToString()), Result.Status, ECustomNavBuildStatus::Success)
			&& TestTrue(TEXT("63 floors mesh"), Result.Mesh.IsValid()))
		{
			TestFalse(FString::Printf(TEXT("63 floors: no errors\n%s"), *Result.Diagnostics.ToString()), Result.Diagnostics.HasErrors());
			// The top floor is the last layer of every column; an unlinked layer would erode away.
			const double TopFloorZ = (CustomNavigation::MaxColumnSpans - 1) * Spacing;
			TestTrue(TEXT("63 floors: top floor present"), MeshBounds(*Result.Mesh).Max.Z > TopFloorZ - 0.5 * Spacing);
		}

		const FCustomNavBuildResult Over = BuildChunks(MakeFloorStack(CustomNavigation::MaxColumnSpans + 1, FloorHalfSize, Spacing), Tower, Settings);
		TestEqual(TEXT("64 floors rejected"), Over.Status, ECustomNavBuildStatus::InvalidInput);
		TestTrue(FString::Printf(TEXT("64 floors: OutputTooLarge\n%s"), *Over.Diagnostics.ToString()), Over.Diagnostics.Contains(ECustomNavDiagnosticCode::OutputTooLarge));
	}

	// The offset of a column's first compact span is 24 bits wide. Reaching it takes about 350 MB of heightfield.
	{
		const FCustomNavBuildSettings Settings;
		const double PlaneHalfSize = 28000.0;
		const FBox Bounds = TestBounds(PlaneHalfSize);
		int64 Width = 0;
		int64 Depth = 0;
		int64 HeightCells = 0;
		TestTrue(TEXT("Span limit: grid size"), CustomNavigation::ComputeGridSize(Bounds, Settings, Width, Depth, HeightCells));
		TestTrue(TEXT("Span limit: grid fits the cell budget"), Width * Depth <= Settings.MaxGridCells);
		TestTrue(TEXT("Span limit: two floors exceed it"), 2 * Width * Depth > CustomNavigation::MaxCompactSpans);

		const FCustomNavBuildResult Result = BuildChunks({MakePlaneChunk(PlaneHalfSize), MakePlaneChunk(PlaneHalfSize, 300.0, true, 2)}, Bounds, Settings);
		TestEqual(TEXT("Too many spans rejected"), Result.Status, ECustomNavBuildStatus::InvalidInput);
		TestTrue(FString::Printf(TEXT("Too many spans: OutputTooLarge\n%s"), *Result.Diagnostics.ToString()),
		         Result.Diagnostics.Contains(ECustomNavDiagnosticCode::OutputTooLarge));
	}

	// Region ids from RC_BORDER_REG on mean "tile border" to the contour builder, which leaves them out of the mesh.
	{
		FCustomNavBuildSettings Settings;
		// One region per island: nothing may erode, filter or merge the 3 x 3 squares away.
		Settings.AgentRadius = 0.f;
		Settings.MinRegionAreaCells = 0;
		Settings.MergeRegionAreaCells = 0;
		Settings.bFilterLedgeSpans = false;
		const int32 IslandsPerRow = 182;
		TestTrue(TEXT("Region limit: more islands than ids"), IslandsPerRow * IslandsPerRow > CustomNavigation::MaxWatershedRegions);
		const double Extent = IslandsPerRow * IslandPitchCells * static_cast<double>(Settings.CellSize);
		const FBox Bounds(FVector(0.0, 0.0, -100.0), FVector(Extent, Extent, 100.0));

		const FCustomNavBuildResult Result = BuildChunks({MakeIslandGrid(IslandsPerRow, Settings.CellSize)}, Bounds, Settings);
		TestEqual(TEXT("Too many regions rejected"), Result.Status, ECustomNavBuildStatus::InvalidInput);
		TestTrue(FString::Printf(TEXT("Too many regions: OutputTooLarge\n%s"), *Result.Diagnostics.ToString()),
		         Result.Diagnostics.Contains(ECustomNavDiagnosticCode::OutputTooLarge));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Recast builder (synchronous, no world)
// ---------------------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRecastBuilderTest, "CustomNavigation.Build.Recast", CustomNavigationTests::Flags)

bool FCustomNavRecastBuilderTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationTests;
	const FCustomNavBuildSettings Settings;
	const double HalfSize = 800.0;

	// Plane -> mesh
	{
		const FCustomNavBuildResult Result = BuildChunks({MakePlaneChunk(HalfSize)}, TestBounds());
		if (!TestEqual(FString::Printf(TEXT("Plane builds\n%s"), *Result.Diagnostics.ToString()), Result.Status, ECustomNavBuildStatus::Success)
			|| !TestTrue(TEXT("Mesh set"), Result.Mesh.IsValid()))
		{
			return false;
		}
		const FCustomNavRegionMesh& Mesh = *Result.Mesh;
		TestTrue(TEXT("Has polygons"), Mesh.NumPolygons() > 0);
		TestEqual(TEXT("Offsets size"), Mesh.PolyOffsets.Num(), Mesh.NumPolygons() + 1);
		TestEqual(TEXT("Area per poly"), Mesh.PolyAreas.Num(), Mesh.NumPolygons());

		// Eroded by the agent radius on every side.
		const double Expected = FMath::Square(2.0 * (HalfSize - Settings.AgentRadius));
		const double Area = Mesh.ComputeProjectedArea();
		TestTrue(FString::Printf(TEXT("Area %.0f close to %.0f"), Area, Expected), FMath::Abs(Area - Expected) < Expected * 0.08);

		for (const FVector& V : Mesh.PolyVertices)
		{
			if (!TestTrue(TEXT("Vertex near the plane (world space)"), FMath::Abs(V.Z) <= Settings.CellHeight * 2.0 && FMath::Abs(V.X) <= HalfSize && FMath::Abs(V.Y) <= HalfSize))
			{
				break;
			}
		}
		TestTrue(TEXT("Detail mesh built"), Mesh.DetailTriangles.Num() > 0 && Mesh.DetailTriangles.Num() == Mesh.DetailTrianglePolys.Num() * 3);
		for (int32 Tri = 0; Tri < Mesh.DetailTrianglePolys.Num(); ++Tri)
		{
			const FVector& A = Mesh.DetailVertices[Mesh.DetailTriangles[Tri * 3]];
			const FVector N = FVector::CrossProduct(Mesh.DetailVertices[Mesh.DetailTriangles[Tri * 3 + 1]] - A, Mesh.DetailVertices[Mesh.DetailTriangles[Tri * 3 + 2]] - A);
			if (!TestTrue(TEXT("Detail triangle faces +Z"), N.Z > 0.0))
			{
				break;
			}
		}
		for (int32 Poly = 0; Poly < Mesh.NumPolygons(); ++Poly)
		{
			double Twice = 0.0;
			const int32 Start = Mesh.PolyOffsets[Poly];
			const int32 Count = Mesh.NumPolygonVerts(Poly);
			for (int32 i = 0; i < Count; ++i)
			{
				const FVector& P = Mesh.PolyVertices[Mesh.PolyIndices[Start + i]];
				const FVector& Q = Mesh.PolyVertices[Mesh.PolyIndices[Start + (i + 1) % Count]];
				Twice += P.X * Q.Y - Q.X * P.Y;
			}
			if (!TestTrue(TEXT("Polygon is CCW from +Z"), Twice > 0.0))
			{
				break;
			}
		}
		TestTrue(TEXT("Timings recorded"), Mesh.StageTimingsMs.Contains(TEXT("Rasterize")));
	}

	// The same plane far from the origin (large world coordinates) still works.
	{
		FCustomNavGeometryChunk Far = MakePlaneChunk(HalfSize);
		const FVector Offset(2000000.0, -3000000.0, 50000.0);
		for (FVector& V : Far.Vertices)
		{
			V += Offset;
		}
		const FCustomNavBuildResult Result = BuildChunks({Far}, TestBounds().ShiftBy(Offset));
		TestEqual(TEXT("Far plane builds"), Result.Status, ECustomNavBuildStatus::Success);
		if (Result.Mesh.IsValid())
		{
			TestTrue(TEXT("Far mesh in world space"), Result.Mesh->MeshBounds.GetCenter().Equals(Offset, 50.0));
		}
	}

	// Downward plane -> nothing walkable
	{
		const FCustomNavBuildResult Result = BuildChunks({MakePlaneChunk(HalfSize, 0.0, false)}, TestBounds());
		TestEqual(TEXT("Downward plane"), Result.Status, ECustomNavBuildStatus::NoWalkableSurface);
		TestTrue(TEXT("Downward diagnostic"), Result.Diagnostics.Contains(ECustomNavDiagnosticCode::NoWalkableSurface));
		TestFalse(TEXT("No mesh"), Result.Mesh.IsValid());
	}

	// Vertical wall only -> nothing walkable
	{
		FCustomNavGeometryChunk Wall;
		Wall.Key = FCustomNavSourceKey(TEXT("Test"), 3);
		Wall.Vertices = {FVector(-500, 0, 0), FVector(500, 0, 0), FVector(500, 0, 300), FVector(-500, 0, 300)};
		Wall.Indices = {0, 1, 2, 0, 2, 3};
		const FCustomNavBuildResult Result = BuildChunks({Wall}, TestBounds());
		TestEqual(TEXT("Wall only"), Result.Status, ECustomNavBuildStatus::NoWalkableSurface);
	}

	// Null-area plane -> nothing walkable
	{
		FCustomNavGeometryChunk Plane = MakePlaneChunk(HalfSize);
		Plane.TriangleAreas = {CustomNavigation::Area::Null, CustomNavigation::Area::Null};
		TestEqual(TEXT("Null area plane"), BuildChunks({Plane}, TestBounds()).Status, ECustomNavBuildStatus::NoWalkableSurface);
	}

	// Obstacle reduces the walkable area
	{
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		Collector.AddPlane(FCustomNavSourceKey(TEXT("Test"), 1), 1, FVector::ZeroVector, FVector2D(HalfSize));
		const FCustomNavBuildResult Plain = BuildChunks(Collector.GetChunks(), TestBounds());
		Collector.AddBox(FCustomNavSourceKey(TEXT("Test"), 2), 1, FBox(FVector(-200, -200, 0), FVector(200, 200, 300)));
		const FCustomNavBuildResult Blocked = BuildChunks(Collector.GetChunks(), TestBounds());
		if (TestEqual(TEXT("Plain ok"), Plain.Status, ECustomNavBuildStatus::Success) && TestEqual(TEXT("Blocked ok"), Blocked.Status, ECustomNavBuildStatus::Success))
		{
			const double PlainArea = Plain.Mesh->ComputeProjectedArea();
			const double BlockedArea = Blocked.Mesh->ComputeProjectedArea();
			// 300 cm tall box (unclimbable): its footprint plus the radius ring is lost, its top (400x400 minus erosion) is gained back.
			TestTrue(FString::Printf(TEXT("Obstacle changes area (%.0f vs %.0f)"), BlockedArea, PlainArea), FMath::Abs(PlainArea - BlockedArea) > 20000.0);
		}
	}

	// Default hardcoded scene builds
	{
		TSharedRef<FCustomNavHardcodedGeometryProvider> Provider = MakeShared<FCustomNavHardcodedGeometryProvider>();
		Provider->AddDefaultTestScene(FVector::ZeroVector, 2000.0);
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		FCustomNavGeometryRequest Request;
		Request.WorldBounds = TestBounds(2200.0);
		TestEqual(TEXT("Scene collects"), Provider->CollectGeometry(Request, Collector, Diagnostics), ECustomNavCollectStatus::Success);
		const FCustomNavBuildResult Result = BuildChunks(Collector.GetChunks(), TestBounds(2200.0));
		TestEqual(FString::Printf(TEXT("Scene builds\n%s"), *Result.Diagnostics.ToString()), Result.Status, ECustomNavBuildStatus::Success);
		if (Result.Mesh.IsValid())
		{
			AddInfo(FString::Printf(TEXT("Test scene: %d polys, %d detail tris, %.2f ms"), Result.Mesh->NumPolygons(), Result.Mesh->DetailTriangles.Num() / 3, Result.TotalBuildMs));
		}
	}

	// Pre-cancelled
	{
		FCustomNavCancellation Cancellation;
		Cancellation.Cancel();
		const FCustomNavBuildResult Result = BuildChunks({MakePlaneChunk(HalfSize)}, TestBounds(), Settings, &Cancellation);
		TestEqual(TEXT("Cancelled"), Result.Status, ECustomNavBuildStatus::Cancelled);
		TestFalse(TEXT("Cancelled has no mesh"), Result.Mesh.IsValid());
	}

	// Malformed snapshot handed directly to the builder does not crash
	{
		FCustomNavBuildSnapshot Broken;
		Broken.Vertices = {0.f, 0.f};
		Broken.Indices = {0, 1, 2};
		const FCustomNavBuildResult Result = FCustomNavRecastBuilder::Build(Broken);
		TestEqual(TEXT("Malformed snapshot"), Result.Status, ECustomNavBuildStatus::InvalidInput);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavSolidTopCostTest, "CustomNavigation.Build.SolidTopCost", CustomNavigationTests::Flags)

/**
 * Cost of the solid-top pass on a large grid: a footprint wider than the region, a second one over cells the first one
 * already cleared, and empty columns between the floor strips. The timing is reported, not checked.
 */
bool FCustomNavSolidTopCostTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationTests;
	static constexpr int32 GridCells = 1024;
	static constexpr double DiamondRadiusScale = 1.5;
	static constexpr double SolidHalfHeight = 20.0;
	static constexpr double InnerMinXScale = -0.45;
	static constexpr double InnerMaxXScale = 0.3;
	static constexpr double InnerMinYScale = -0.35;
	static constexpr double InnerMaxYScale = 0.25;
	static constexpr double VertexToleranceCells = 2.0;
	FCustomNavBuildSettings Settings;
	// Polygons are enough to see where the floor is left; the detail mesh would only lengthen the build.
	Settings.bBuildDetailMesh = false;
	const double HalfSize = 0.5 * GridCells * Settings.CellSize;
	const double Radius = DiamondRadiusScale * HalfSize;

	FCustomNavGeometryChunk Chunk = MakeStripFloor(HalfSize, Settings.CellSize);
	// Wider than the region: the snapshot clips it to an octagon that leaves only the corners of the grid outside.
	const TArray<FVector2D> Diamond = {
		FVector2D(Radius, 0.0), FVector2D(0.0, Radius), FVector2D(-Radius, 0.0), FVector2D(0.0, -Radius)};
	Chunk.SolidVolumes.Add(MakeSolidTop(Diamond, -SolidHalfHeight, SolidHalfHeight));
	const FVector2D InnerMin(InnerMinXScale * HalfSize, InnerMinYScale * HalfSize);
	const FVector2D InnerMax(InnerMaxXScale * HalfSize, InnerMaxYScale * HalfSize);
	const TArray<FVector2D> Inner = {
		InnerMin, FVector2D(InnerMax.X, InnerMin.Y), InnerMax, FVector2D(InnerMin.X, InnerMax.Y)};
	Chunk.SolidVolumes.Add(MakeSolidTop(Inner, -SolidHalfHeight, SolidHalfHeight));

	const FCustomNavBuildResult Result = BuildChunks({Chunk}, TestBounds(HalfSize), Settings);
	if (!TestEqual(FString::Printf(TEXT("Strip floor builds\n%s"), *Result.Diagnostics.ToString()), Result.Status,
			ECustomNavBuildStatus::Success)
		|| !TestTrue(TEXT("Mesh set"), Result.Mesh.IsValid()))
	{
		return false;
	}
	const FCustomNavRegionMesh& Mesh = *Result.Mesh;
	TestTrue(TEXT("Solid volume stage timed"), Mesh.StageTimingsMs.Contains(TEXT("SolidVolumes")));
	AddInfo(FString::Printf(TEXT("Solid volumes on %d x %d cells: %.2f ms of %.2f ms in all"), GridCells, GridCells,
		Mesh.StageTimingsMs.FindRef(TEXT("SolidVolumes")), Result.TotalBuildMs));

	TestTrue(TEXT("Corners outside the footprint stay walkable"), Mesh.NumPolygons() > 0);
	const double MinFootprintDistance = Radius - VertexToleranceCells * Settings.CellSize;
	for (const FVector& Vertex : Mesh.PolyVertices)
	{
		const double Distance = FMath::Abs(Vertex.X) + FMath::Abs(Vertex.Y);
		if (!TestTrue(FString::Printf(TEXT("Vertex (%.0f, %.0f) outside the footprint"), Vertex.X, Vertex.Y),
				Distance >= MinFootprintDistance))
		{
			break;
		}
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Coordinator (manual executor)
// ---------------------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavCoordinatorPublishTest, "CustomNavigation.Coordinator.Publish", CustomNavigationTests::Flags)

bool FCustomNavCoordinatorPublishTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationTests;
	FCoordinatorEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Sub = *Env.Subsystem;
	const FCustomNavRegionRequest Request = Env.MakeRequest();

	int32 FinishedCount = 0;
	Sub.OnRegionBuildFinished.AddLambda([&FinishedCount](const FCustomNavRegionKey&, const FCustomNavRegionStatus&) { ++FinishedCount; });

	const uint64 Revision = Sub.RequestRegionBuild(Request);
	TestTrue(TEXT("Revision returned"), Revision > 0);
	TestEqual(TEXT("Pending"), Sub.GetRegionStatus(Request.Key).State, ECustomNavRegionState::Pending);
	TestEqual(TEXT("Nothing launched before flush"), Sub.GetLaunchedJobCount(), 0);

	Sub.FlushPendingBuilds();
	TestEqual(TEXT("One job launched"), Sub.GetLaunchedJobCount(), 1);
	TestEqual(TEXT("Building"), Sub.GetRegionStatus(Request.Key).State, ECustomNavRegionState::Building);
	TestTrue(TEXT("Job running"), Sub.IsBuildRunning());
	TestFalse(TEXT("Nothing published yet"), Sub.GetPublishedRegion(Request.Key).IsValid());

	// Sharing: an identical request while building starts nothing new.
	TestEqual(TEXT("Identical request shares revision"), Sub.RequestRegionBuild(Request), Revision);
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("Still one job"), Sub.GetLaunchedJobCount(), 1);

	Env.Queue->RunWorkers();
	TestFalse(TEXT("Worker alone does not publish"), Sub.GetPublishedRegion(Request.Key).IsValid());
	TestTrue(TEXT("Still building until the game thread drains the result"), Sub.IsBuildRunning());
	TestEqual(TEXT("Zero budget still applies one result"), Sub.ProcessCompletedBuilds(0.0), 1);
	TestEqual(TEXT("Queue empty afterwards"), Sub.ProcessCompletedBuilds(), 0);

	const FCustomNavRegionStatus Status = Sub.GetRegionStatus(Request.Key);
	TestEqual(FString::Printf(TEXT("Outcome\n%s"), *Status.LastDiagnostics.ToString()), Status.LastOutcome, ECustomNavBuildStatus::Success);
	TestEqual(TEXT("Ready"), Status.State, ECustomNavRegionState::Ready);
	TestEqual(TEXT("Published revision"), Status.PublishedRevision, Revision);
	TestEqual(TEXT("Delegate fired once"), FinishedCount, 1);
	FCustomNavRegionMeshPtr Mesh = Sub.GetPublishedRegion(Request.Key);
	TestTrue(TEXT("Mesh published"), Mesh.IsValid() && Mesh->NumPolygons() > 0);
	TestFalse(TEXT("Slot free"), Sub.IsBuildRunning());

	// Ready + identical request: shared, nothing new.
	TestEqual(TEXT("Identical request after ready"), Sub.RequestRegionBuild(Request), Revision);
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("No rebuild"), Sub.GetLaunchedJobCount(), 1);

	// Geometry change outside the region does not dirty it; inside does.
	Sub.InvalidateGeometry(FBox(FVector(50000, 50000, 0), FVector(50100, 50100, 100)));
	TestEqual(TEXT("Far change ignored"), Sub.GetRegionStatus(Request.Key).State, ECustomNavRegionState::Ready);
	Sub.InvalidateGeometry(FBox(FVector(0, 0, 0), FVector(100, 100, 100)));
	const FCustomNavRegionStatus Dirty = Sub.GetRegionStatus(Request.Key);
	TestEqual(TEXT("Near change dirties"), Dirty.State, ECustomNavRegionState::Pending);
	TestTrue(TEXT("Old mesh is stale"), Dirty.bPublishedIsStale);
	TestFalse(TEXT("Stale hidden by default"), Sub.GetPublishedRegion(Request.Key).IsValid());
	TestTrue(TEXT("Stale available on request"), Sub.GetPublishedRegion(Request.Key, true) == Mesh);

	// Mesh outlives the world.
	Env.World.DestroyTestWorld(false);
	TestTrue(TEXT("Mesh held by consumer survives"), Mesh.IsValid() && Mesh->NumPolygons() > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavCoordinatorStaleTest, "CustomNavigation.Coordinator.StaleResult", CustomNavigationTests::Flags)

bool FCustomNavCoordinatorStaleTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationTests;
	FCoordinatorEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Sub = *Env.Subsystem;
	const FCustomNavRegionRequest Request = Env.MakeRequest();

	const uint64 RevisionN = Sub.RequestRegionBuild(Request);
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("Job N launched"), Sub.GetLaunchedJobCount(), 1);

	// Geometry changes while job N is in flight.
	Env.Provider->AddBox(FBox(FVector(-200, -200, 0), FVector(200, 200, 300)));
	Sub.InvalidateAll();
	const uint64 RevisionN1 = Sub.GetRegionStatus(Request.Key).DesiredRevision;
	TestTrue(TEXT("Revision advanced"), RevisionN1 > RevisionN);

	// One job per world: N+1 waits for the slot.
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("N+1 not launched while N runs"), Sub.GetLaunchedJobCount(), 1);

	// Complete N: must be discarded.
	Env.RunAll();
	FCustomNavRegionStatus Status = Sub.GetRegionStatus(Request.Key);
	TestEqual(TEXT("N discarded"), Status.DiscardedCompletions, 1);
	TestEqual(TEXT("Nothing published from N"), Status.PublishedRevision, uint64(0));
	TestEqual(TEXT("Still pending"), Status.State, ECustomNavRegionState::Pending);

	// N+1 runs and publishes.
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("N+1 launched"), Sub.GetLaunchedJobCount(), 2);
	Env.RunAll();
	Status = Sub.GetRegionStatus(Request.Key);
	TestEqual(TEXT("N+1 published"), Status.PublishedRevision, RevisionN1);
	TestEqual(TEXT("Ready"), Status.State, ECustomNavRegionState::Ready);

	// A completion for a removed region is discarded without crashing.
	Sub.InvalidateAll();
	Sub.FlushPendingBuilds();
	Sub.RemoveRegion(Request.Key);
	Env.RunAll();
	TestFalse(TEXT("Removed region not resurrected"), Sub.HasRegion(Request.Key));
	TestFalse(TEXT("Slot freed after discarded completion"), Sub.IsBuildRunning());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavCoordinatorTeardownTest, "CustomNavigation.Coordinator.Teardown", CustomNavigationTests::Flags)

bool FCustomNavCoordinatorTeardownTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationTests;
	FCoordinatorEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	TSharedRef<FManualQueue> Queue = Env.Queue;
	UCustomNavigationWorldSubsystem* Sub = Env.Subsystem;
	TWeakObjectPtr<UCustomNavigationWorldSubsystem> WeakSub(Sub);

	int32 FinishedCount = 0;
	Sub->OnRegionBuildFinished.AddLambda([&FinishedCount](const FCustomNavRegionKey&, const FCustomNavRegionStatus&) { ++FinishedCount; });

	Sub->RequestRegionBuild(Env.MakeRequest());
	Sub->FlushPendingBuilds();
	TestEqual(TEXT("Job launched"), Queue->Workers.Num(), 1);

	// Destroy the world (and drop the provider) while the job is in flight.
	Env.World.DestroyTestWorld(/*bForceGarbageCollect*/ false);
	Env.Provider.Reset();
	TestTrue(TEXT("Subsystem closing"), !WeakSub.IsValid() || WeakSub->IsClosing());

	// The worker still has valid input (it owns its snapshot) and finishes; its result is never applied.
	TestEqual(TEXT("Worker ran"), Queue->RunWorkers(), 1);
	if (WeakSub.IsValid())
	{
		TestEqual(TEXT("Closing subsystem drains nothing"), WeakSub->ProcessCompletedBuilds(), 0);
		TestFalse(TEXT("Nothing published after teardown"), WeakSub->HasRegion(FCustomNavRegionKey(TEXT("Region"), TEXT("Default"))));
	}
	TestEqual(TEXT("No broadcast after teardown"), FinishedCount, 0);

	// Same again, but the subsystem is garbage collected before the job even runs.
	FCoordinatorEnv Env2;
	if (!Env2.Init(*this))
	{
		return false;
	}
	TWeakObjectPtr<UCustomNavigationWorldSubsystem> WeakSub2(Env2.Subsystem);
	Env2.Subsystem->RequestRegionBuild(Env2.MakeRequest());
	Env2.Subsystem->FlushPendingBuilds();
	Env2.Subsystem = nullptr;
	Env2.World.DestroyTestWorld(/*bForceGarbageCollect*/ true);
	TestFalse(TEXT("Subsystem collected"), WeakSub2.IsValid());
	// The job pushes into a completion queue only it still references; the result is freed with the job.
	TestEqual(TEXT("Job after GC runs without touching the subsystem"), Env2.Queue->RunWorkers(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavCoordinatorFailuresTest, "CustomNavigation.Coordinator.Failures", CustomNavigationTests::Flags)

bool FCustomNavCoordinatorFailuresTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationTests;
	IgnoreBuildWarnings(*this);
	FCoordinatorEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Sub = *Env.Subsystem;

	// Invalid settings: rejected on the game thread, no worker launched.
	{
		FCustomNavRegionRequest Request = Env.MakeRequest(TEXT("BadSettings"));
		Request.Settings.AgentHeight = 1.f;
		Sub.RequestRegionBuild(Request);
		Sub.FlushPendingBuilds();
		const FCustomNavRegionStatus Status = Sub.GetRegionStatus(Request.Key);
		TestEqual(TEXT("Invalid settings outcome"), Status.LastOutcome, ECustomNavBuildStatus::InvalidInput);
		TestEqual(TEXT("Invalid settings state"), Status.State, ECustomNavRegionState::Failed);
		TestTrue(TEXT("Invalid settings diagnostic"), Status.LastDiagnostics.Contains(ECustomNavDiagnosticCode::InvalidSettings));
		TestEqual(TEXT("No job for invalid input"), Sub.GetLaunchedJobCount(), 0);
		Sub.RemoveRegion(Request.Key);
	}

	// Invalid geometry from a provider.
	{
		TSharedRef<FCustomNavHardcodedGeometryProvider> Bad = MakeShared<FCustomNavHardcodedGeometryProvider>(TEXT("Bad"));
		Bad->AddTriangles({FVector(0, 0, 0), FVector(100, 0, 0), FVector(0, 100, NAN)}, {0, 1, 2});
		const FCustomNavGeometryProviderHandle Handle = Sub.RegisterGeometryProvider(Bad);
		const FCustomNavRegionRequest Request = Env.MakeRequest(TEXT("BadGeometry"));
		Sub.RequestRegionBuild(Request);
		Sub.FlushPendingBuilds();
		const FCustomNavRegionStatus Status = Sub.GetRegionStatus(Request.Key);
		TestEqual(TEXT("Bad geometry outcome"), Status.LastOutcome, ECustomNavBuildStatus::InvalidInput);
		TestTrue(TEXT("Bad geometry diagnostic"), Status.LastDiagnostics.Contains(ECustomNavDiagnosticCode::NonFiniteVertex));
		TestEqual(TEXT("No job for bad geometry"), Sub.GetLaunchedJobCount(), 0);
		Sub.UnregisterGeometryProvider(Handle);
		Sub.RemoveRegion(Request.Key);
	}

	// Provider failure.
	{
		Env.Provider->SetFailCollection(true);
		const FCustomNavRegionRequest Request = Env.MakeRequest(TEXT("ProviderFails"));
		Sub.RequestRegionBuild(Request);
		Sub.FlushPendingBuilds();
		const FCustomNavRegionStatus Status = Sub.GetRegionStatus(Request.Key);
		TestEqual(TEXT("Provider failure outcome"), Status.LastOutcome, ECustomNavBuildStatus::CollectionFailed);
		TestTrue(TEXT("Provider failure diagnostic"), Status.LastDiagnostics.Contains(ECustomNavDiagnosticCode::ProviderFailed));
		Env.Provider->SetFailCollection(false);

		// Identical request after a failure retries.
		Sub.RequestRegionBuild(Request);
		Sub.FlushPendingBuilds();
		Env.RunAll();
		TestEqual(TEXT("Retry succeeds"), Sub.GetRegionStatus(Request.Key).LastOutcome, ECustomNavBuildStatus::Success);
		Sub.RemoveRegion(Request.Key);
	}

	// Two providers seeing the same source.
	{
		const int32 JobsBefore = Sub.GetLaunchedJobCount();
		TSharedRef<FCustomNavHardcodedGeometryProvider> Twin = MakeShared<FCustomNavHardcodedGeometryProvider>();
		Twin->AddPlane(FVector::ZeroVector, FVector2D(800.0)); // same domain, part id and payload as Env.Provider
		const FCustomNavGeometryProviderHandle TwinHandle = Sub.RegisterGeometryProvider(Twin);
		const FCustomNavRegionRequest Request = Env.MakeRequest(TEXT("Twins"));
		Sub.RequestRegionBuild(Request);
		Sub.FlushPendingBuilds();
		Env.RunAll();
		FCustomNavRegionStatus Status = Sub.GetRegionStatus(Request.Key);
		TestEqual(TEXT("Identical duplicates build"), Status.LastOutcome, ECustomNavBuildStatus::Success);
		TestTrue(TEXT("Duplicate reported"), Status.LastDiagnostics.Contains(ECustomNavDiagnosticCode::DuplicateSourceSkipped));
		TestEqual(TEXT("One job"), Sub.GetLaunchedJobCount(), JobsBefore + 1);

		// Same key, different payload, same priority -> conflict.
		// Part ids keep growing after Clear(), so use a fresh provider to reproduce the same key.
		Sub.UnregisterGeometryProvider(TwinHandle);
		TSharedRef<FCustomNavHardcodedGeometryProvider> Rival = MakeShared<FCustomNavHardcodedGeometryProvider>();
		Rival->AddPlane(FVector::ZeroVector, FVector2D(500.0));
		const FCustomNavGeometryProviderHandle RivalHandle = Sub.RegisterGeometryProvider(Rival);
		Sub.FlushPendingBuilds();
		Status = Sub.GetRegionStatus(Request.Key);
		TestEqual(TEXT("Conflict outcome"), Status.LastOutcome, ECustomNavBuildStatus::CollectionFailed);
		TestTrue(TEXT("Conflict diagnostic"), Status.LastDiagnostics.Contains(ECustomNavDiagnosticCode::SourceConflict));
		TestTrue(TEXT("Last good mesh still available as stale"), Sub.GetPublishedRegion(Request.Key, true).IsValid());
		Sub.UnregisterGeometryProvider(RivalHandle);
	}

	// Empty world.
	{
		Env.Provider->Clear();
		const FCustomNavRegionRequest Request = Env.MakeRequest(TEXT("Empty"));
		Sub.RequestRegionBuild(Request);
		Sub.FlushPendingBuilds();
		TestEqual(TEXT("No geometry outcome"), Sub.GetRegionStatus(Request.Key).LastOutcome, ECustomNavBuildStatus::NoGeometry);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Real async path (dedicated build thread + completion queue drained by the ticker)
// ---------------------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavCoordinatorSchedulingTest, "CustomNavigation.Coordinator.Scheduling", CustomNavigationTests::Flags)

bool FCustomNavCoordinatorSchedulingTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationTests;
	FCoordinatorEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Sub = *Env.Subsystem;
	double& Time = *Env.Time;
	const FCustomNavRegionRequest Request = Env.MakeRequest();

	FCustomNavSchedulingPolicy Policy;
	Policy.DebounceSeconds = 0.1;
	Policy.MaxLatencySeconds = 1.0;
	Sub.SetSchedulingPolicy(Policy);

	// --- Debounce: nothing starts until the region has been quiet long enough. ---
	Time = 0.0;
	Sub.RequestRegionBuild(Request);
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("Debounce: not started at once"), Sub.GetLaunchedJobCount(), 0);
	Time = 0.05;
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("Debounce: not started inside the window"), Sub.GetLaunchedJobCount(), 0);
	Time = 0.1;
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("Debounce: started after the quiet period"), Sub.GetLaunchedJobCount(), 1);
	Env.RunAll();
	TestEqual(TEXT("Debounce: ready"), Sub.GetRegionStatus(Request.Key).State, ECustomNavRegionState::Ready);

	// --- Max latency: a change every 50 ms never lets debounce expire, the region still starts after 1 s. ---
	const double LatencyStart = 10.0;
	for (int32 Step = 0; Step < 20; ++Step)
	{
		Time = LatencyStart + Step * 0.05;
		Sub.InvalidateAll();
		Sub.FlushPendingBuilds();
	}
	TestEqual(TEXT("Latency: not started while changes keep coming"), Sub.GetLaunchedJobCount(), 1);
	Time = LatencyStart + 1.0;
	Sub.InvalidateAll();
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("Latency: started at first change + MaxLatency"), Sub.GetLaunchedJobCount(), 2);
	Env.RunAll();
	TestEqual(TEXT("Latency: ready"), Sub.GetRegionStatus(Request.Key).State, ECustomNavRegionState::Ready);

	// --- Starvation guard: a running job is not cancelled forever. ---
	Time = 20.0;
	Sub.InvalidateAll();
	Time = 20.1;
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("Churn: job A launched"), Sub.GetLaunchedJobCount(), 3);
	const int32 DiscardedBefore = Sub.GetRegionStatus(Request.Key).DiscardedCompletions;
	Time = 20.2;
	Sub.InvalidateAll(); // early change: A is cancelled and its result discarded
	Env.RunAll();
	TestEqual(TEXT("Churn: A discarded"), Sub.GetRegionStatus(Request.Key).DiscardedCompletions, DiscardedBefore + 1);

	Time = 20.35;
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("Churn: job B launched"), Sub.GetLaunchedJobCount(), 4);
	const uint64 RevisionB = Sub.GetRegionStatus(Request.Key).DesiredRevision;
	Time = 21.0;
	Sub.InvalidateAll(); // the oldest unpublished change is 1 s old: B is protected
	Env.RunAll();
	FCustomNavRegionStatus Status = Sub.GetRegionStatus(Request.Key);
	TestEqual(TEXT("Churn: B not discarded"), Status.DiscardedCompletions, DiscardedBefore + 1);
	TestEqual(TEXT("Churn: B published"), Status.PublishedRevision, RevisionB);
	TestTrue(TEXT("Churn: B flagged stale"), Status.bPublishedIsStale);
	TestEqual(TEXT("Churn: still pending"), Status.State, ECustomNavRegionState::Pending);
	TestTrue(TEXT("Churn: diagnostic"), Status.LastDiagnostics.Contains(ECustomNavDiagnosticCode::PublishedUnderChurn));
	TestFalse(TEXT("Churn: no current mesh"), Sub.GetPublishedRegion(Request.Key).IsValid());
	TestTrue(TEXT("Churn: stale mesh available"), Sub.GetPublishedRegion(Request.Key, true).IsValid());

	Time = 21.2;
	Sub.FlushPendingBuilds();
	Env.RunAll();
	Status = Sub.GetRegionStatus(Request.Key);
	TestEqual(TEXT("Churn: settles to ready"), Status.State, ECustomNavRegionState::Ready);
	TestFalse(TEXT("Churn: current"), Status.bPublishedIsStale);

	// --- Churn protection ends as soon as anything but geometry changes: here a provider leaves. ---
	TSharedRef<FCustomNavHardcodedGeometryProvider> Extra = MakeShared<FCustomNavHardcodedGeometryProvider>(TEXT("Extra"));
	Extra->AddBox(FBox(FVector(300, 300, 0), FVector(500, 500, 200)));
	Time = 25.0;
	const FCustomNavGeometryProviderHandle ExtraHandle = Sub.RegisterGeometryProvider(Extra);
	Time = 25.2;
	Sub.FlushPendingBuilds();
	Env.RunAll();
	Status = Sub.GetRegionStatus(Request.Key);
	TestEqual(FString::Printf(TEXT("Leave: ready with the extra provider (state %d, launched %d, discarded %d)\n%s"), int32(Status.State),
	                         Sub.GetLaunchedJobCount(), Status.DiscardedCompletions, *Status.LastDiagnostics.ToString()),
	          Status.State, ECustomNavRegionState::Ready);
	const uint64 PublishedWithExtra = Status.PublishedRevision;

	Time = 26.0;
	Sub.InvalidateAll();
	Time = 26.2;
	Sub.FlushPendingBuilds(); // job D
	Time = 27.0;
	Sub.InvalidateAll(); // D is protected now
	const int32 DiscardedBeforeLeave = Sub.GetRegionStatus(Request.Key).DiscardedCompletions;
	Sub.UnregisterGeometryProvider(ExtraHandle); // D's input set is gone: cancelled, protection dropped
	Env.RunAll();
	Status = Sub.GetRegionStatus(Request.Key);
	TestEqual(TEXT("Leave: D discarded"), Status.DiscardedCompletions, DiscardedBeforeLeave + 1);
	TestEqual(TEXT("Leave: published revision unchanged"), Status.PublishedRevision, PublishedWithExtra);
	TestFalse(TEXT("Leave: no diagnostic from D"), Status.LastDiagnostics.Contains(ECustomNavDiagnosticCode::PublishedUnderChurn));
	Time = 27.2;
	Sub.FlushPendingBuilds();
	Env.RunAll();
	TestEqual(TEXT("Leave: ready without the provider"), Sub.GetRegionStatus(Request.Key).State, ECustomNavRegionState::Ready);

	// --- Same, but the job already finished and its result waits in the queue: cancelling it is too late. ---
	TSharedRef<FCustomNavHardcodedGeometryProvider> Late = MakeShared<FCustomNavHardcodedGeometryProvider>(TEXT("Late"));
	Late->AddBox(FBox(FVector(-500, -500, 0), FVector(-300, -300, 200)));
	Time = 30.0;
	const FCustomNavGeometryProviderHandle LateHandle = Sub.RegisterGeometryProvider(Late);
	Time = 30.2;
	Sub.FlushPendingBuilds();
	Env.RunAll();
	Status = Sub.GetRegionStatus(Request.Key);
	TestEqual(TEXT("Queued: ready with the late provider"), Status.State, ECustomNavRegionState::Ready);
	const uint64 PublishedWithLate = Status.PublishedRevision;

	Time = 31.0;
	Sub.InvalidateAll();
	Time = 31.2;
	Sub.FlushPendingBuilds(); // job E
	Env.Queue->RunWorkers(); // E succeeded; its result is queued, not applied
	const int32 DiscardedBeforeQueued = Sub.GetRegionStatus(Request.Key).DiscardedCompletions;
	Sub.UnregisterGeometryProvider(LateHandle);
	Time = 32.5;
	Sub.InvalidateAll(); // starving now; must not protect E again
	Sub.ProcessCompletedBuilds();
	Status = Sub.GetRegionStatus(Request.Key);
	TestEqual(TEXT("Queued: E discarded"), Status.DiscardedCompletions, DiscardedBeforeQueued + 1);
	TestEqual(TEXT("Queued: published revision unchanged"), Status.PublishedRevision, PublishedWithLate);
	TestFalse(TEXT("Queued: no diagnostic from E"), Status.LastDiagnostics.Contains(ECustomNavDiagnosticCode::PublishedUnderChurn));
	Time = 32.7;
	Sub.FlushPendingBuilds();
	Env.RunAll();
	TestEqual(TEXT("Queued: ready without the provider"), Sub.GetRegionStatus(Request.Key).State, ECustomNavRegionState::Ready);
	Sub.RemoveRegion(Request.Key);

	// --- Pending limit: overflow is Deferred, observable, and promoted in FIFO order. ---
	Policy.DebounceSeconds = 0.0;
	Policy.MaxPendingRegions = 2;
	Sub.SetSchedulingPolicy(Policy);
	Time = 30.0;
	const FCustomNavRegionRequest R1 = Env.MakeRequest(TEXT("R1"));
	const FCustomNavRegionRequest R2 = Env.MakeRequest(TEXT("R2"));
	const FCustomNavRegionRequest R3 = Env.MakeRequest(TEXT("R3"));
	Sub.RequestRegionBuild(R1);
	Sub.RequestRegionBuild(R2);
	Sub.RequestRegionBuild(R3);
	TestEqual(TEXT("Limit: two pending"), Sub.NumPendingRegions(), 2);
	TestEqual(TEXT("Limit: one deferred"), Sub.NumDeferredRegions(), 1);
	TestEqual(TEXT("Limit: R2 pending"), Sub.GetRegionStatus(R2.Key).State, ECustomNavRegionState::Pending);
	TestEqual(TEXT("Limit: R3 deferred"), Sub.GetRegionStatus(R3.Key).State, ECustomNavRegionState::Deferred);
	Sub.RequestRegionBuild(R3); // repeated request does not duplicate it
	TestEqual(TEXT("Limit: still one deferred"), Sub.NumDeferredRegions(), 1);

	Sub.FlushPendingBuilds();
	TestEqual(TEXT("Limit: R1 building"), Sub.GetRegionStatus(R1.Key).State, ECustomNavRegionState::Building);
	TestEqual(TEXT("Limit: R3 promoted"), Sub.GetRegionStatus(R3.Key).State, ECustomNavRegionState::Pending);
	TestEqual(TEXT("Limit: nothing deferred"), Sub.NumDeferredRegions(), 0);
	for (int32 Round = 0; Round < 3; ++Round)
	{
		Sub.FlushPendingBuilds();
		Env.RunAll();
	}
	TestEqual(TEXT("Limit: R1 ready"), Sub.GetRegionStatus(R1.Key).State, ECustomNavRegionState::Ready);
	TestEqual(TEXT("Limit: R2 ready"), Sub.GetRegionStatus(R2.Key).State, ECustomNavRegionState::Ready);
	TestEqual(TEXT("Limit: R3 ready"), Sub.GetRegionStatus(R3.Key).State, ECustomNavRegionState::Ready);

	// --- Providers that do not report changes: the mesh is marked unsupported for dynamic correctness. ---
	Status = Sub.GetRegionStatus(R1.Key);
	TestFalse(TEXT("Dynamic: reporting provider is supported"), Status.bDynamicCorrectnessUnsupported);
	TestFalse(TEXT("Dynamic: no warning"), Status.LastDiagnostics.Contains(ECustomNavDiagnosticCode::ProviderChangesNotReported));

	Env.Provider->SetReportsGeometryChanges(false);
	Sub.InvalidateAll();
	for (int32 Round = 0; Round < 3; ++Round)
	{
		Sub.FlushPendingBuilds();
		Env.RunAll();
	}
	Status = Sub.GetRegionStatus(R1.Key);
	TestEqual(TEXT("Dynamic: still builds"), Status.State, ECustomNavRegionState::Ready);
	TestTrue(TEXT("Dynamic: flagged unsupported"), Status.bDynamicCorrectnessUnsupported);
	TestTrue(TEXT("Dynamic: warning"), Status.LastDiagnostics.Contains(ECustomNavDiagnosticCode::ProviderChangesNotReported));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavCoordinatorReentryTest, "CustomNavigation.Coordinator.ProviderReentry", CustomNavigationTests::Flags)

bool FCustomNavCoordinatorReentryTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationTests;
	FCoordinatorEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Sub = *Env.Subsystem;
	TSharedRef<FCallbackProvider> Callback = MakeShared<FCallbackProvider>();
	Callback->AddPlane(FVector(5000.0, 0.0, 0.0), FVector2D(800.0)); // only for the re-created region below
	Sub.RegisterGeometryProvider(Callback);

	// --- A provider that invalidates during every collection (zero debounce) must not trap the game thread. ---
	const FCustomNavRegionRequest Request = Env.MakeRequest();
	Sub.RequestRegionBuild(Request);
	Callback->OnCollect = [&Sub]() { Sub.InvalidateAll(); };
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("Churning provider: one collection per pass"), Callback->CollectCount, 1);
	TestEqual(TEXT("Churning provider: nothing launched"), Sub.GetLaunchedJobCount(), 0);
	TestEqual(TEXT("Churning provider: still pending"), Sub.GetRegionStatus(Request.Key).State, ECustomNavRegionState::Pending);
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("Churning provider: next pass retries"), Callback->CollectCount, 2);
	Callback->OnCollect = nullptr;
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("Quiet provider: launched"), Sub.GetLaunchedJobCount(), 1);
	Env.RunAll();
	TestEqual(TEXT("Quiet provider: ready"), Sub.GetRegionStatus(Request.Key).State, ECustomNavRegionState::Ready);

	// --- A provider that calls FlushPendingBuilds from CollectGeometry cannot start a second build. ---
	const FCustomNavRegionRequest A = Env.MakeRequest(TEXT("A"));
	const FCustomNavRegionRequest B = Env.MakeRequest(TEXT("B"));
	Sub.RequestRegionBuild(A);
	Sub.RequestRegionBuild(B);
	Callback->OnCollect = [&Sub]() { Sub.FlushPendingBuilds(); };
	const int32 LaunchedBefore = Sub.GetLaunchedJobCount();
	Sub.FlushPendingBuilds();
	Callback->OnCollect = nullptr;
	TestEqual(TEXT("Nested flush: one job"), Sub.GetLaunchedJobCount(), LaunchedBefore + 1);
	TestEqual(TEXT("Nested flush: A building"), Sub.GetRegionStatus(A.Key).State, ECustomNavRegionState::Building);
	TestEqual(TEXT("Nested flush: B waits"), Sub.GetRegionStatus(B.Key).State, ECustomNavRegionState::Pending);
	TestEqual(TEXT("Nested flush: one queued job"), Env.Queue->Workers.Num(), 1);
	Env.RunAll();
	Sub.FlushPendingBuilds();
	Env.RunAll();
	TestEqual(TEXT("Nested flush: A ready"), Sub.GetRegionStatus(A.Key).State, ECustomNavRegionState::Ready);
	TestEqual(TEXT("Nested flush: B ready"), Sub.GetRegionStatus(B.Key).State, ECustomNavRegionState::Ready);

	// --- Removing and re-creating a region during its own first collection. Both records reach revision 1. ---
	const FCustomNavRegionRequest Original = Env.MakeRequest(TEXT("Moved"));
	FCustomNavRegionRequest Moved = Original;
	Moved.WorldBounds = TestBounds().ShiftBy(FVector(5000.0, 0.0, 0.0));
	TestEqual(TEXT("Recreate: first revision"), Sub.RequestRegionBuild(Original), uint64(1));
	bool bFired = false;
	uint64 MovedRevision = 0;
	Callback->OnCollect = [&Sub, &bFired, &MovedRevision, &Original, &Moved]()
	{
		if (!bFired)
		{
			bFired = true;
			Sub.RemoveRegion(Original.Key);
			MovedRevision = Sub.RequestRegionBuild(Moved);
		}
	};
	const int32 LaunchedBeforeRecreate = Sub.GetLaunchedJobCount();
	Sub.FlushPendingBuilds();
	Callback->OnCollect = nullptr;
	TestEqual(TEXT("Recreate: replacement has the same revision"), MovedRevision, uint64(1));
	TestEqual(TEXT("Recreate: old collection not dispatched"), Sub.GetLaunchedJobCount(), LaunchedBeforeRecreate);
	TestEqual(TEXT("Recreate: replacement pending"), Sub.GetRegionStatus(Moved.Key).State, ECustomNavRegionState::Pending);
	TestFalse(TEXT("Recreate: nothing published"), Sub.GetPublishedRegion(Moved.Key, true).IsValid());
	Sub.FlushPendingBuilds();
	Env.RunAll();
	TestEqual(TEXT("Recreate: replacement ready"), Sub.GetRegionStatus(Moved.Key).State, ECustomNavRegionState::Ready);
	if (const FCustomNavRegionMeshPtr Mesh = Sub.GetPublishedRegion(Moved.Key))
	{
		for (const FVector& V : Mesh->PolyVertices)
		{
			if (!TestTrue(FString::Printf(TEXT("Recreate: mesh at the new location (x = %.0f)"), V.X), V.X > 3000.0))
			{
				break;
			}
		}
	}
	else
	{
		AddError(TEXT("Recreate: no mesh"));
	}

	// --- A listener that retries a synchronously failing region from OnRegionBuildFinished must not recurse. ---
	const FCustomNavRegionRequest Failing = Env.MakeRequest(TEXT("Failing"));
	Env.Provider->SetFailCollection(true);
	Sub.RequestRegionBuild(Failing);
	int32 FailCount = 0;
	const FDelegateHandle ListenerHandle = Sub.OnRegionBuildFinished.AddLambda(
		[&Sub, &FailCount, &Failing](const FCustomNavRegionKey& Key, const FCustomNavRegionStatus& Status)
		{
			if (Key == Failing.Key && Status.State == ECustomNavRegionState::Failed)
			{
				++FailCount;
				Sub.RequestRegionBuild(Failing);
				Sub.FlushPendingBuilds();
			}
		});
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("Failing retry: one attempt per pass"), FailCount, 1);
	TestEqual(TEXT("Failing retry: queued for the next pass"), Sub.GetRegionStatus(Failing.Key).State, ECustomNavRegionState::Pending);
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("Failing retry: next pass tries again"), FailCount, 2);
	Sub.OnRegionBuildFinished.Remove(ListenerHandle);
	Env.Provider->SetFailCollection(false);
	Sub.FlushPendingBuilds();
	Env.RunAll();
	TestEqual(TEXT("Failing retry: recovers"), Sub.GetRegionStatus(Failing.Key).State, ECustomNavRegionState::Ready);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavCoordinatorOriginShiftTest, "CustomNavigation.Coordinator.OriginShift", CustomNavigationTests::Flags)

bool FCustomNavCoordinatorOriginShiftTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationTests;
	FCoordinatorEnv Env;
	if (!Env.Init(*this))
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Sub = *Env.Subsystem;
	UWorld* World = Env.World.GetTestWorld();
	const FCustomNavRegionRequest Request = Env.MakeRequest();
	// The same instance under a second handle: it must still be shifted only once.
	const FCustomNavGeometryProviderHandle SecondHandle = Sub.RegisterGeometryProvider(Env.Provider.ToSharedRef());
	TestTrue(TEXT("Second handle for the same provider"), SecondHandle.IsValid());

	Sub.RequestRegionBuild(Request);
	Sub.FlushPendingBuilds();
	Env.RunAll();
	TestEqual(TEXT("Built before the shift"), Sub.GetRegionStatus(Request.Key).State, ECustomNavRegionState::Ready);
	const FCustomNavRegionMeshPtr MeshBefore = Sub.GetPublishedRegion(Request.Key);
	if (!TestTrue(TEXT("Mesh before the shift"), MeshBefore.IsValid()))
	{
		return false;
	}
	const FBox BoxBefore = MeshBounds(*MeshBefore);

	// Another world's shift is ignored.
	FCoreDelegates::PostWorldOriginOffset.Broadcast(nullptr, FIntVector::ZeroValue, FIntVector(500, 0, 0));
	TestEqual(TEXT("Other world ignored"), Sub.GetOriginGeneration(), uint64(0));

	// Moving the origin by +500 X moves every position by -500 X. The old mesh is in the old frame: dropped.
	FCoreDelegates::PostWorldOriginOffset.Broadcast(World, FIntVector::ZeroValue, FIntVector(500, 0, 0));
	TestEqual(TEXT("Generation advanced"), Sub.GetOriginGeneration(), uint64(1));
	TestFalse(TEXT("Old-frame mesh dropped"), Sub.GetPublishedRegion(Request.Key, true).IsValid());
	TestEqual(TEXT("Rebuilding"), Sub.GetRegionStatus(Request.Key).State, ECustomNavRegionState::Pending);

	// A shift between dispatch and completion: the result is in the previous frame and is discarded.
	Sub.FlushPendingBuilds();
	const int32 DiscardedBefore = Sub.GetRegionStatus(Request.Key).DiscardedCompletions;
	FCoreDelegates::PostWorldOriginOffset.Broadcast(World, FIntVector(500, 0, 0), FIntVector(1000, 0, 0));
	Env.RunAll();
	FCustomNavRegionStatus Status = Sub.GetRegionStatus(Request.Key);
	TestEqual(TEXT("Old-frame result discarded"), Status.DiscardedCompletions, DiscardedBefore + 1);
	TestEqual(TEXT("Nothing published"), Status.PublishedRevision, uint64(0));
	TestEqual(TEXT("Still pending"), Status.State, ECustomNavRegionState::Pending);

	// Two shifts of +500 X moved everything by -1000 X: the bounds and the provider's world-space plane alike.
	// The rebuilt mesh is the old one moved by the full offset, once, although the provider has two handles.
	Sub.FlushPendingBuilds();
	Env.RunAll();
	TestEqual(TEXT("Ready in the new frame"), Sub.GetRegionStatus(Request.Key).State, ECustomNavRegionState::Ready);
	if (const FCustomNavRegionMeshPtr Mesh = Sub.GetPublishedRegion(Request.Key))
	{
		const FVector Expected = FVector(-1000.0, 0.0, 0.0);
		const FBox BoxAfter = MeshBounds(*Mesh);
		TestTrue(FString::Printf(TEXT("Mesh followed the world: %s -> %s"), *BoxBefore.ToString(), *BoxAfter.ToString()),
		         BoxAfter.Min.Equals(BoxBefore.Min + Expected, 1.0) && BoxAfter.Max.Equals(BoxBefore.Max + Expected, 1.0));
	}
	else
	{
		AddError(TEXT("No mesh after the shift"));
	}

	// --- A provider re-submits already-rebased bounds and flushes from its shift callback. ---
	// The region is moved before the callback, so the submitted bounds are kept exactly, and nothing is collected
	// until the shift has finished.
	TSharedRef<FCallbackProvider> Rebaser = MakeShared<FCallbackProvider>();
	FCallbackProvider* RebaserPtr = &Rebaser.Get();
	const FCustomNavGeometryProviderHandle RebaserHandle = Sub.RegisterGeometryProvider(Rebaser);
	FCustomNavRegionRequest Rebased = Request;
	Rebased.WorldBounds = TestBounds().ShiftBy(FVector(-1500.0, 0.0, 0.0)); // three shifts of +500 X in total
	int32 CollectsDuringShift = -1;
	RebaserPtr->OnShift = [&Sub, &Rebased, &CollectsDuringShift, RebaserPtr](const FVector&)
	{
		const int32 CollectsBefore = RebaserPtr->CollectCount;
		Sub.RequestRegionBuild(Rebased);
		Sub.FlushPendingBuilds();
		CollectsDuringShift = RebaserPtr->CollectCount - CollectsBefore;
	};
	FCoreDelegates::PostWorldOriginOffset.Broadcast(World, FIntVector(1000, 0, 0), FIntVector(1500, 0, 0));
	RebaserPtr->OnShift = nullptr;
	TestEqual(TEXT("Rebased: no collection inside the shift"), CollectsDuringShift, 0);
	TestEqual(TEXT("Rebased: pending after the shift"), Sub.GetRegionStatus(Request.Key).State, ECustomNavRegionState::Pending);
	const int32 CollectsBeforeFlush = RebaserPtr->CollectCount;
	Sub.FlushPendingBuilds();
	TestEqual(TEXT("Rebased: collected on the next pass"), RebaserPtr->CollectCount, CollectsBeforeFlush + 1);
	TestTrue(FString::Printf(TEXT("Rebased: exact submitted bounds %s, collected %s"), *Rebased.WorldBounds.ToString(),
	                         *RebaserPtr->LastCollectBounds.ToString()),
	         RebaserPtr->LastCollectBounds == Rebased.WorldBounds);
	Env.RunAll();
	TestEqual(TEXT("Rebased: ready"), Sub.GetRegionStatus(Request.Key).State, ECustomNavRegionState::Ready);
	Sub.UnregisterGeometryProvider(RebaserHandle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavAsyncSmokeTest, "CustomNavigation.Coordinator.AsyncSmoke", CustomNavigationTests::Flags)

bool FCustomNavAsyncSmokeTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationTests;
	struct FState
	{
		FTestWorldWrapper World;
		UCustomNavigationWorldSubsystem* Subsystem = nullptr;
		FCustomNavRegionKey Key{TEXT("Smoke"), TEXT("Default")};
		uint64 Revision = 0;
		double StartTime = 0.0;
		bool bWorkerOffGameThread = false;
		FString WorkerThreadName;
	};
	TSharedRef<FState> State = MakeShared<FState>();

	if (!State->World.CreateTestWorld(EWorldType::Game))
	{
		State->World.ForwardErrorMessages(this);
		return false;
	}
	State->Subsystem = UCustomNavigationWorldSubsystem::Get(State->World.GetTestWorld());
	if (!TestNotNull(TEXT("Subsystem"), State->Subsystem))
	{
		return false;
	}

	// Default executor, wrapped only to observe the worker thread.
	TSharedRef<FCustomNavBuildExecutor, ESPMode::ThreadSafe> Default = FCustomNavBuildExecutor::MakeDefault();
	TSharedRef<FCustomNavBuildExecutor, ESPMode::ThreadSafe> Observed = MakeShared<FCustomNavBuildExecutor, ESPMode::ThreadSafe>();
	Observed->LaunchWorker = [Default, StatePtr = &State.Get()](TUniqueFunction<void()>&& Work)
	{
		Default->LaunchWorker([StatePtr, Work = MoveTemp(Work)]() mutable
		{
			// Written before the result is queued, read after the game thread dequeued it (the queue orders memory).
			StatePtr->bWorkerOffGameThread = !IsInGameThread();
			StatePtr->WorkerThreadName = FThreadManager::GetThreadName(FPlatformTLS::GetCurrentThreadId());
			Work();
		});
	};
	State->Subsystem->SetBuildExecutorForTesting(Observed);

	TSharedRef<FCustomNavHardcodedGeometryProvider> Provider = MakeShared<FCustomNavHardcodedGeometryProvider>();
	Provider->AddDefaultTestScene(FVector::ZeroVector, 2000.0);
	State->Subsystem->RegisterGeometryProvider(Provider);

	FCustomNavRegionRequest Request;
	Request.Key = State->Key;
	Request.WorldBounds = TestBounds(2200.0);
	State->Revision = State->Subsystem->RequestRegionBuild(Request);
	State->StartTime = FPlatformTime::Seconds();

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]() -> bool
	{
		const FCustomNavRegionStatus Status = State->Subsystem->GetRegionStatus(State->Key);
		const bool bDone = Status.State == ECustomNavRegionState::Ready || Status.State == ECustomNavRegionState::Failed;
		const bool bTimedOut = FPlatformTime::Seconds() - State->StartTime > 20.0;
		if (!bDone && !bTimedOut)
		{
			return false;
		}
		TestFalse(TEXT("Async build finished in time"), bTimedOut);
		TestEqual(FString::Printf(TEXT("Async outcome\n%s"), *Status.LastDiagnostics.ToString()), Status.LastOutcome, ECustomNavBuildStatus::Success);
		TestEqual(TEXT("Async revision"), Status.PublishedRevision, State->Revision);
		TestTrue(TEXT("Worker ran off the game thread"), State->bWorkerOffGameThread);
		TestEqual(TEXT("Worker ran on the dedicated build thread"), State->WorkerThreadName, FString(TEXT("CustomNavBuild")));
		const FCustomNavRegionMeshPtr Mesh = State->Subsystem->GetPublishedRegion(State->Key);
		TestTrue(TEXT("Async mesh"), Mesh.IsValid() && Mesh->NumPolygons() > 0);
		State->World.DestroyTestWorld(false);
		return true;
	}));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
