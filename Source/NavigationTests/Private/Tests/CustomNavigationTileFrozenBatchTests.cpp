// Created by Stalker7274

#include "Tests/CustomNavigationTileBuildListener.h"
#include "Tests/CustomNavigationTileChurnEdit.h"
#include "Tests/CustomNavigationTileChurnReport.h"
#include "Tests/CustomNavigationTileChurnSimulation.h"
#include "Tests/CustomNavigationTileMovingObstacle.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Build/CustomNavigationSnapshot.h"
#include "Build/CustomNavigationTileGrid.h"
#include "Data/Struct/CustomNavigationGeometryRequest.h"
#include "Geometry/CustomNavigationGeometryCollector.h"
#include "Geometry/CustomNavigationHardcodedProvider.h"
#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A stale mesh is the complete mesh of one earlier moment, never a mixture of tiles from different moments
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileFrozenRevisionTest, "CustomNavigation.Tiles.FrozenRevision", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileFrozenRevisionTest::RunTest(const FString& Parameters)
{
	constexpr int32 NumFrames = 300;
	constexpr int32 MinStaleMeshes = 3;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center(700.0, 100.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("FrozenRevision"), TEXT("Default"));
	FCustomNavTileMovingObstacle Obstacle(Env, Center);
	Obstacle.MoveTo(0);
	FCustomNavRegionMeshPtr Latest = Env.BuildRegion(Key, Center);
	if (!Latest.IsValid())
	{
		return false;
	}

	FCustomNavTileChurnSimulation Simulation(Env, Key);
	TMap<uint64, int32> FrameByRevision;
	FrameByRevision.Reserve(NumFrames);
	TArray<FCustomNavRegionMeshPtr> StaleMeshes;
	for (int32 Frame = 0; Frame < NumFrames; ++Frame)
	{
		Simulation.BeginFrame();
		Obstacle.MoveTo(Frame);
		FrameByRevision.Add(Subsystem.GetRegionStatus(Key).DesiredRevision, Frame);
		Simulation.EndFrame();
		const FCustomNavRegionMeshPtr Mesh = Subsystem.GetPublishedRegion(Key, true);
		if (Mesh != Latest)
		{
			StaleMeshes.Add(Mesh);
			Latest = Mesh;
		}
	}
	TestTrue(
		*FString::Printf(TEXT("%d stale meshes published"), StaleMeshes.Num()), StaleMeshes.Num() >= MinStaleMeshes);

	// Compare each with a clean build of the obstacle's place at that revision.
	FCustomNavSchedulingPolicy Immediate;
	Immediate.DebounceSeconds = 0.0;
	Subsystem.SetSchedulingPolicy(Immediate);
	for (const FCustomNavRegionMeshPtr& Stale : StaleMeshes)
	{
		const int32* const Frame = FrameByRevision.Find(Stale->Revision);
		if (!TestNotNull(TEXT("The stale mesh has the revision of a simulated frame"), Frame))
		{
			return false;
		}
		Obstacle.MoveTo(*Frame);
		const FString Name = FString::Printf(TEXT("Frame%d"), *Frame);
		const FCustomNavRegionKey CleanKey(*Name, TEXT("Default"));
		const FCustomNavRegionMeshPtr Clean = Env.BuildRegion(CleanKey, Center);
		if (!Clean.IsValid())
		{
			return false;
		}
		TestTrue(
			*FString::Printf(TEXT("%s: same polygon vertices"), *Name), Stale->PolyVertices == Clean->PolyVertices);
		TestTrue(*FString::Printf(TEXT("%s: same polygons"), *Name),
			Stale->PolyIndices == Clean->PolyIndices && Stale->PolyOffsets == Clean->PolyOffsets);
		TestTrue(*FString::Printf(TEXT("%s: same detail mesh"), *Name), Stale->DetailVertices == Clean->DetailVertices);
		Subsystem.RemoveRegion(CleanKey);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Geometry changes leave a frozen batch alone; a change of the region's inputs drops it
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileFrozenBatchTest, "CustomNavigation.Tiles.FrozenBatch", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileFrozenBatchTest::RunTest(const FString& Parameters)
{
	constexpr double QuietSeconds = 2.0;
	constexpr double EditHalfSize = 50.0;
	/** Every tile bakes for one frame. */
	constexpr double BatchSeconds = FCustomNavTileTestEnv::NumTiles / FCustomNavTileChurnSimulation::FramesPerSecond;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center(-300.0, 600.0, 0.0);
	const FVector MovedCenter = Center + FVector(FCustomNavTileTestEnv::TileSize, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("FrozenBatch"), TEXT("Default"));
	Env.AddFloor(Center, 2.0 * FCustomNavTileTestEnv::TileSize);
	const FCustomNavRegionMeshPtr First = Env.BuildRegion(Key, Center);
	if (!First.IsValid())
	{
		return false;
	}

	// Once a change has interrupted each of the four tiles, the batch is frozen and its first tile is baking.
	FCustomNavTileChurnSimulation Simulation(Env, Key);
	FCustomNavTileChurnEdit Edit;
	Edit.Bounds = FBox(Center - FVector(EditHalfSize), Center + FVector(EditHalfSize));
	Edit.FramePeriod = 1;
	if (!TestTrue(TEXT("Every tile interrupted"), Simulation.RunUntilDiscarded(Edit, FCustomNavTileTestEnv::NumTiles)))
	{
		return false;
	}
	const FCustomNavRegionStatus Frozen = Subsystem.GetRegionStatus(Key);
	const FCustomNavTileBuildListener Listener(Subsystem, Key);
	TestEqual(TEXT("Frozen: nothing published yet"), Frozen.PublishedRevision, First->Revision);

	Simulation.Run(BatchSeconds, Edit);
	const FCustomNavRegionStatus Published = Subsystem.GetRegionStatus(Key);
	TestEqual(TEXT("Changes drop no frozen tile"), Published.DiscardedCompletions, Frozen.DiscardedCompletions);
	TestEqual(TEXT("Published once"), Listener.GetPublishedRevisions().Num(), 1);
	TestEqual(TEXT("Published the frozen revision"), Published.PublishedRevision, Frozen.DesiredRevision);
	TestTrue(TEXT("Published as stale"), Published.bPublishedIsStale);
	TestEqual(TEXT("The later changes are queued"), Published.State, ECustomNavRegionState::Pending);
	Env.TestDirtyTiles(TEXT("Published"), Key, {FIntPoint(0, 0), FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(1, 1)});

	// New bounds while the next frozen batch is baking: none of its tiles may reach a mesh.
	if (!TestTrue(TEXT("Interrupted again"), Simulation.RunUntilDiscarded(Edit, FCustomNavTileTestEnv::NumTiles)))
	{
		return false;
	}
	TestTrue(TEXT("New bounds accepted"), Env.RequestRegion(Key, MovedCenter) > 0);
	const FCustomNavTileChurnReport Moved = Simulation.RunQuiet(QuietSeconds);
	TestEqual(TEXT("New bounds: one mesh"), Moved.NumPublished, 1);
	const FCustomNavRegionMeshPtr Mesh = Subsystem.GetPublishedRegion(Key);
	if (!TestTrue(TEXT("New bounds: a current mesh"), Mesh.IsValid()))
	{
		return false;
	}
	Env.TestTileLayout(TEXT("New bounds"), *Mesh, MovedCenter);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Under constant changes a failed or empty batch keeps the last mesh, and the region recovers by itself
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileFrozenFailureTest, "CustomNavigation.Tiles.FrozenFailure", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileFrozenFailureTest::RunTest(const FString& Parameters)
{
	/** Longer than MaxLatencySeconds and a batch of four tiles [s]. */
	constexpr double ChurnSeconds = 1.5;
	constexpr double QuietSeconds = 2.0;
	constexpr double EditHalfSize = 50.0;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center(150.0, -450.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("FrozenFailure"), TEXT("Default"));
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	const FCustomNavRegionMeshPtr First = Env.BuildRegion(Key, Center);
	if (!First.IsValid())
	{
		return false;
	}
	FCustomNavTileChurnSimulation Simulation(Env, Key);
	FCustomNavTileChurnEdit Edit;
	Edit.Bounds = FBox(Center - FVector(EditHalfSize), Center + FVector(EditHalfSize));
	Edit.FramePeriod = 1;

	// The provider fails in the pass that interrupts the last tile and so freezes the batch.
	constexpr int32 AllButLastTile = FCustomNavTileTestEnv::NumTiles - 1;
	if (!TestTrue(TEXT("Three tiles interrupted"), Simulation.RunUntilDiscarded(Edit, AllButLastTile)))
	{
		return false;
	}
	Env.GetProvider().SetFailCollection(true);
	TestTrue(TEXT("The last tile interrupted"), Simulation.RunUntilDiscarded(Edit, 1));
	const FCustomNavRegionStatus Failed = Subsystem.GetRegionStatus(Key);
	TestEqual(TEXT("Failed: outcome"), Failed.LastOutcome, ECustomNavBuildStatus::CollectionFailed);
	TestTrue(TEXT("Failed: the last mesh stays visible"), Subsystem.GetPublishedRegion(Key, true) == First);
	Env.GetProvider().SetFailCollection(false);
	TestTrue(TEXT("Published again under the same changes"), Simulation.Run(ChurnSeconds, Edit).NumPublished > 0);

	// All geometry is gone: the batch is complete without a single job.
	Env.GetProvider().Clear();
	Simulation.Run(ChurnSeconds, Edit);
	const FCustomNavRegionMeshPtr Last = Subsystem.GetPublishedRegion(Key, true);
	const FCustomNavTileChurnReport Empty = Simulation.Run(ChurnSeconds, Edit);
	TestEqual(TEXT("Empty: outcome"), Subsystem.GetRegionStatus(Key).LastOutcome, ECustomNavBuildStatus::NoGeometry);
	TestEqual(TEXT("Empty: no jobs"), Empty.NumJobs, 0);
	TestTrue(TEXT("Empty: the last mesh stays visible"), Subsystem.GetPublishedRegion(Key, true) == Last);

	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	Subsystem.InvalidateAll();
	Simulation.RunQuiet(QuietSeconds);
	TestTrue(TEXT("Current mesh once the geometry is back"), Subsystem.GetPublishedRegion(Key).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavTileCurrentOnlyTransitionTest,
	"CustomNavigation.Tiles.CurrentOnlyTransition", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileCurrentOnlyTransitionTest::RunTest(const FString& Parameters)
{
	constexpr double EditHalfSize = 50.0;
	constexpr double BatchSeconds = FCustomNavTileTestEnv::NumTiles / FCustomNavTileChurnSimulation::FramesPerSecond;
	constexpr double QuietSeconds = 2.0;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("CurrentOnlyTransition"), TEXT("Default"));
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	const FCustomNavRegionMeshPtr First = Env.BuildRegion(Key, Center);
	if (!First.IsValid())
	{
		return false;
	}

	FCustomNavTileChurnSimulation Simulation(Env, Key);
	FCustomNavTileChurnEdit Edit;
	Edit.Bounds = FBox::BuildAABB(Center, FVector(EditHalfSize));
	Edit.FramePeriod = 1;
	if (!TestTrue(TEXT("Every tile interrupted"), Simulation.RunUntilDiscarded(Edit, FCustomNavTileTestEnv::NumTiles)))
	{
		return false;
	}
	TestTrue(TEXT("A frozen tile is in flight"), Subsystem.IsBuildRunning());

	constexpr double ReplacementDebounceSeconds = 1.0;
	constexpr double ReplacementMaxLatencySeconds = 10.0;
	FCustomNavSchedulingPolicy Policy;
	Policy.bPublishStaleUnderChurn = false;
	Policy.DebounceSeconds = ReplacementDebounceSeconds;
	Policy.MaxLatencySeconds = ReplacementMaxLatencySeconds;
	Subsystem.SetSchedulingPolicy(Policy);
	const FCustomNavTileBuildListener Listener(Subsystem, Key);
	const int32 JobsBeforeOptOut = Subsystem.GetLaunchedJobCount();
	Simulation.Run(BatchSeconds, Edit);
	TestEqual(TEXT("No obsolete tiles are dispatched after the in-flight tile completes"),
		Subsystem.GetLaunchedJobCount(), JobsBeforeOptOut);
	TestEqual(TEXT("No obsolete frozen batch publishes after opting out"), Listener.GetPublishedRevisions().Num(), 0);
	TestTrue(TEXT("The previous publication is retained"), Subsystem.GetPublishedRegion(Key, true) == First);
	const FCustomNavRegionStatus Pending = Subsystem.GetRegionStatus(Key);
	TestEqual(TEXT("The dirty tiles are retained for the next batch"), Pending.DirtyTiles.Num(),
		FCustomNavTileTestEnv::NumTiles);

	Simulation.RunQuiet(QuietSeconds);
	const FCustomNavRegionMeshPtr Current = Subsystem.GetPublishedRegion(Key);
	if (!TestTrue(TEXT("A current mesh publishes after the changes stop"), Current.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("The replacement is the pending revision"), Current->Revision, Pending.DesiredRevision);
	TestEqual(TEXT("Only the current revision published"), Listener.GetPublishedRevisions().Num(), 1);

	Subsystem.SetSchedulingPolicy(FCustomNavSchedulingPolicy());
	if (!TestTrue(TEXT("Another batch is frozen"), Simulation.RunUntilDiscarded(Edit, FCustomNavTileTestEnv::NumTiles)))
	{
		return false;
	}
	Env.RunJobs();
	TestFalse(TEXT("No worker is active between frozen tiles"), Subsystem.IsBuildRunning());
	Subsystem.SetSchedulingPolicy(Policy);
	const int32 JobsBeforeNextTile = Subsystem.GetLaunchedJobCount();
	Simulation.Run(BatchSeconds, Edit);
	TestEqual(TEXT("Opting out between tiles does not dispatch the next frozen tile"), Subsystem.GetLaunchedJobCount(),
		JobsBeforeNextTile);
	TestTrue(TEXT("The last good publication is retained after opting out between tiles"),
		Subsystem.GetPublishedRegion(Key, true) == Current);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileFrozenSnapshotBudgetTest, "CustomNavigation.Tiles.FrozenSnapshotBudget", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileFrozenSnapshotBudgetTest::RunTest(const FString& Parameters)
{
	constexpr double EditHalfSize = 50.0;
	constexpr double ChurnSeconds = 1.5;
	constexpr double QuietSeconds = 2.0;
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("FrozenSnapshotBudget"), TEXT("Default"));
	const FCustomNavBuildSettings Settings = FCustomNavTileTestEnv::MakeSettings(true);
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	const FCustomNavRegionMeshPtr First = Env.BuildRegion(Key, Center);
	if (!First.IsValid())
	{
		return false;
	}

	FCustomNavDiagnostics GridDiagnostics;
	const FCustomNavTileGrid Grid =
		FCustomNavTileGrid::Make(FCustomNavTileTestEnv::MakeRegionBounds(Center), Settings, GridDiagnostics);
	if (!TestTrue(TEXT("Grid is valid"), Grid.IsValid()))
	{
		return false;
	}
	SIZE_T MinSnapshotBytes = TNumericLimits<SIZE_T>::Max();
	SIZE_T MaxSnapshotBytes = 0;
	for (const FIntPoint& Coord : Grid.GetAllTiles())
	{
		FCustomNavDiagnostics Diagnostics;
		FCustomNavGeometryCollector Collector(Diagnostics);
		FCustomNavGeometryRequest Request;
		Request.WorldBounds = Grid.GetInputBounds(Coord);
		Request.KeepBounds = Grid.GetClipBounds(Coord);
		const ECustomNavCollectStatus Collected = Env.GetProvider().CollectGeometry(Request, Collector, Diagnostics);
		if (!TestEqual(TEXT("Collected a tile floor"), Collected, ECustomNavCollectStatus::Success))
		{
			return false;
		}
		FCustomNavBuildSnapshot Snapshot;
		const ECustomNavBuildStatus BuildStatus = CustomNavigation::BuildSnapshot(FCustomNavBuildToken(),
			Grid.MakeSnapshotFrame(Coord), Settings, Collector.GetChunks(), Snapshot, Diagnostics);
		if (!TestEqual(TEXT("Built a tile input snapshot"), BuildStatus, ECustomNavBuildStatus::Success))
		{
			return false;
		}
		const SIZE_T SnapshotBytes = Snapshot.GetRetainedSize();
		MinSnapshotBytes = FMath::Min(MinSnapshotBytes, SnapshotBytes);
		MaxSnapshotBytes = FMath::Max(MaxSnapshotBytes, SnapshotBytes);
	}
	const bool bOnlyOneSnapshotFits = MaxSnapshotBytes / 2 < MinSnapshotBytes;
	if (!TestTrue(TEXT("The test budget can hold any one tile snapshot but not two"), bOnlyOneSnapshotFits))
	{
		return false;
	}
	FCustomNavTileChurnSimulation Simulation(Env, Key);
	FCustomNavSchedulingPolicy Policy;
	Policy.MaxFrozenSnapshotBytes = MaxSnapshotBytes;
	Subsystem.SetSchedulingPolicy(Policy);
	FCustomNavTileChurnEdit Edit;
	Edit.Bounds = FBox::BuildAABB(Center, FVector(EditHalfSize));
	Edit.FramePeriod = 1;
	const bool bAllTilesInterrupted = Simulation.RunUntilDiscarded(Edit, FCustomNavTileTestEnv::NumTiles);
	if (!TestTrue(TEXT("Every tile was interrupted"), bAllTilesInterrupted))
	{
		return false;
	}
	TestFalse(TEXT("The over-budget freeze dispatches no job"), Subsystem.IsBuildRunning());
	const FCustomNavRegionStatus Pending = Subsystem.GetRegionStatus(Key);
	TestEqual(TEXT("All dirty tiles remain queued"), Pending.DirtyTiles.Num(), FCustomNavTileTestEnv::NumTiles);
	TestTrue(TEXT("The last good publication remains accessible"), Subsystem.GetPublishedRegion(Key, true) == First);

	const FCustomNavTileChurnReport Churning = Simulation.Run(ChurnSeconds, Edit);
	TestEqual(TEXT("An over-budget stale batch does not publish under churn"), Churning.NumPublished, 0);
	TestTrue(TEXT("Incremental tile jobs still run under churn"), Churning.NumJobs > 0);

	FCustomNavTileChurnEdit LocalEdit = Edit;
	const FVector TileCenter = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint::ZeroValue);
	LocalEdit.Bounds = FBox::BuildAABB(TileCenter, FVector(EditHalfSize));
	TestEqual(TEXT("The local edit affects one tile"), Grid.FindTilesOverlapping(LocalEdit.Bounds).Num(), 1);
	const double LocalChurnSeconds = Policy.MaxLatencySeconds * FCustomNavTileTestEnv::NumTiles + QuietSeconds;
	const FCustomNavTileChurnReport LocalChurning = Simulation.Run(LocalChurnSeconds, LocalEdit);
	TestTrue(TEXT("Stale publication resumes at the same budget when only one tile keeps changing"),
		LocalChurning.NumPublished > 0);
	TestFalse(TEXT("Current-only lookup still hides stale builds"), Subsystem.GetPublishedRegion(Key).IsValid());

	Simulation.RunQuiet(QuietSeconds);
	const FCustomNavRegionMeshPtr Current = Subsystem.GetPublishedRegion(Key);
	TestTrue(TEXT("A current mesh publishes once incremental work can finish"),
		Current.IsValid() && Current->Revision > First->Revision);
	return true;
}

#endif
