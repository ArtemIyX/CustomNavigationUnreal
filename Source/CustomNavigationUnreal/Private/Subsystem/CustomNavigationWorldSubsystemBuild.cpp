// Created by Stalker7274

#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Build/CustomNavigationRecastBuilder.h"
#include "Build/CustomNavigationSnapshotClipper.h"
#include "Build/CustomNavigationBuildThread.h"
#include "Data/Struct/CustomNavigationBuildCompletionQueue.h"
#include "Data/Struct/CustomNavigationCollectionStamp.h"
#include "HAL/PlatformTime.h"

TSharedRef<FCustomNavBuildExecutor, ESPMode::ThreadSafe> FCustomNavBuildExecutor::MakeDefault()
{
	TSharedRef<FCustomNavBuildExecutor, ESPMode::ThreadSafe> Result = MakeShared<FCustomNavBuildExecutor, ESPMode::ThreadSafe>();
	Result->LaunchWorker = [](TUniqueFunction<void()>&& Work)
	{
		FCustomNavBuildThread::Enqueue(MoveTemp(Work));
	};
	return Result;
}

bool UCustomNavigationWorldSubsystem::TryStartBuild(const FCustomNavRegionKey& Key)
{
	FRegionRecord* Record = Regions.Find(Key);
	if (!Record)
	{
		return false;
	}
	if (Record->Tiles.IsValid())
	{
		return TryStartTileBuild(Key);
	}

	// Copy what the build needs: providers may re-enter the subsystem and change the map.
	const FBox Bounds = Record->WorldBounds;
	const FCustomNavBuildSettings Settings = Record->Settings;
	const FCustomNavCollectionStamp Stamp = MakeCollectionStamp(*Record);
	Record->bPending = false;
	Record = nullptr;

	// --- Collection (game thread) ---
	FCustomNavDiagnostics Diagnostics;
	FCustomNavGeometryCollector Collector(Diagnostics);
	FCustomNavGeometryRequest GeometryRequest;
	GeometryRequest.WorldBounds = Bounds;
	GeometryRequest.KeepBounds = FCustomNavSnapshotClipper::ComputeClipBounds(Bounds, Settings);
	GeometryRequest.AgentProfile = Key.AgentProfile;
	GeometryRequest.MaxSlopeDegrees = Settings.MaxSlopeDegrees;
	bool bDynamicUnsupported = false;
	const bool bIsCollected = CollectGeometry(GeometryRequest, Collector, Diagnostics, bDynamicUnsupported);

	Record = FindCollectedRecord(Stamp, Diagnostics);
	if (!Record)
	{
		return false;
	}
	if (!bIsCollected)
	{
		FinishWithoutWorker(*Record, ECustomNavBuildStatus::CollectionFailed, MoveTemp(Diagnostics));
		return false;
	}

	// --- Validation + freeze (game thread) ---
	const TSharedRef<FCustomNavBuildSnapshot, ESPMode::ThreadSafe> Snapshot =
		MakeShared<FCustomNavBuildSnapshot, ESPMode::ThreadSafe>();
	const ECustomNavBuildStatus SnapshotStatus = CustomNavigation::BuildSnapshot(
		MakeToken(Stamp), Bounds, Settings, Collector.GetChunks(), *Snapshot, Diagnostics);
	if (SnapshotStatus != ECustomNavBuildStatus::Success)
	{
		FinishWithoutWorker(*Record, SnapshotStatus, MoveTemp(Diagnostics));
		return false;
	}
	DispatchBuild(*Record, Snapshot, MoveTemp(Diagnostics), bDynamicUnsupported);
	return true;
}

FCustomNavBuildToken UCustomNavigationWorldSubsystem::MakeToken(const FCustomNavCollectionStamp& Stamp)
{
	FCustomNavBuildToken Token;
	Token.WorldLifetimeId = WorldLifetimeId;
	Token.Key = Stamp.Key;
	Token.DesiredRevision = Stamp.DesiredRevision;
	Token.RequestId = NextRequestId++;
	Token.RegionInstanceId = Stamp.InstanceId;
	Token.OriginGeneration = Stamp.OriginGeneration;
	Token.InputGeneration = Stamp.InputGeneration;
	Token.TileCoord = Stamp.TileCoord;
	return Token;
}

void UCustomNavigationWorldSubsystem::DispatchBuild(FRegionRecord& Record,
	const TSharedRef<FCustomNavBuildSnapshot, ESPMode::ThreadSafe>& Snapshot,
	FCustomNavDiagnostics&& CollectDiagnostics, const bool bDynamicUnsupported)
{
	const FCustomNavBuildToken& Token = Snapshot->Token;
	TSharedRef<FCustomNavCancellation, ESPMode::ThreadSafe> Cancellation = MakeShared<FCustomNavCancellation, ESPMode::ThreadSafe>();
	const double DispatchTime = Now();
	Record.RunningRequestId = Token.RequestId;
	Record.RunningCancellation = Cancellation;
	Record.RunningDispatchTime = DispatchTime;
	Record.RunningInputGeneration = Token.InputGeneration;
	// A region that already waited past the latency limit (long queue, deferral, churn) must not be cancelled again.
	// A tile is never protected on its own: a change cancels it only when it touches that tile, and a batch that keeps
	// losing tiles to changes is frozen as a whole instead (FreezeTiles).
	Record.bRunningProtected = !Token.IsTile() && IsStarving(Record, DispatchTime);
	Record.bRunningDynamicUnsupported = bDynamicUnsupported;
	Record.RunningCollectDiagnostics = MoveTemp(CollectDiagnostics);
	ActiveRequestId = Token.RequestId;
	ActiveKey = Record.Key;
	++LaunchedJobCount;

	UE_LOG(LogCustomNavigation, Verbose, TEXT("Dispatch %s: %d tris, %d verts"), *Token.ToString(), Snapshot->NumTriangles(), Snapshot->NumVertices());

	TSharedPtr<const FCustomNavBuildSnapshot, ESPMode::ThreadSafe> ConstSnapshot = Snapshot;
	TSharedRef<FCustomNavBuildCompletionQueue, ESPMode::ThreadSafe> CompletionQueue = Completions.ToSharedRef();

	// The job owns only plain data: the snapshot, the cancellation flag and the completion queue.
	// It does not touch the world, the providers or any UObject, and does not call back into the game thread:
	// the subsystem picks the result up from the queue in its ticker.
	Executor->LaunchWorker([ConstSnapshot, Cancellation, CompletionQueue]() mutable
	{
		FCustomNavBuildResult BuildResult = FCustomNavRecastBuilder::Build(*ConstSnapshot, &Cancellation.Get());
		ConstSnapshot.Reset(); // release the input as soon as the build is done
		CompletionQueue->Results.Enqueue(MoveTemp(BuildResult));
	});
	EnsureTicker();
}

void UCustomNavigationWorldSubsystem::SetBuildExecutorForTesting(TSharedPtr<FCustomNavBuildExecutor, ESPMode::ThreadSafe> InExecutor)
{
	check(IsInGameThread());
	Executor = InExecutor.IsValid() ? InExecutor : TSharedPtr<FCustomNavBuildExecutor, ESPMode::ThreadSafe>(FCustomNavBuildExecutor::MakeDefault());
}
