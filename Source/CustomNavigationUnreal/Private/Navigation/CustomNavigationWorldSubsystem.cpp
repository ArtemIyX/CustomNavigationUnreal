// Created by Stalker7274

#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Navigation/Internal/CustomNavigationSnapshot.h"
#include "Navigation/Internal/CustomNavigationRecastBuilder.h"
#include "Navigation/CustomNavigationBuildThread.h"
#include "Navigation/CustomNavigationSnapshotClipper.h"
#include "Navigation/CustomNavigationPathQuery.h"
#include "Navigation/CustomNavigationCollectionStamp.h"
#include "Navigation/CustomNavigationTiledRegion.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CoreDelegates.h"
#include <atomic>

#include UE_INLINE_GENERATED_CPP_BY_NAME(CustomNavigationWorldSubsystem)

namespace CustomNavigationPrivate
{
	static std::atomic<uint64> GNextWorldLifetimeId{1};

	static const FName StageCollectName(TEXT("Collect"));
	static const FName StageScheduleName(TEXT("Schedule"));

	static float GCompletionBudgetMs = 1.0f;
	static FAutoConsoleVariableRef CVarCompletionBudgetMs(
		TEXT("CustomNav.CompletionBudgetMs"),
		GCompletionBudgetMs,
		TEXT("Game-thread time per tick for applying finished navmesh builds, per world. At least one result is always applied. <= 0: no limit."),
		ECVF_Default);
}

TSharedRef<FCustomNavBuildExecutor, ESPMode::ThreadSafe> FCustomNavBuildExecutor::MakeDefault()
{
	TSharedRef<FCustomNavBuildExecutor, ESPMode::ThreadSafe> Result = MakeShared<FCustomNavBuildExecutor, ESPMode::ThreadSafe>();
	Result->LaunchWorker = [](TUniqueFunction<void()>&& Work)
	{
		FCustomNavBuildThread::Enqueue(MoveTemp(Work));
	};
	return Result;
}

UCustomNavigationWorldSubsystem* UCustomNavigationWorldSubsystem::Get(const UWorld* World)
{
	return World ? World->GetSubsystem<UCustomNavigationWorldSubsystem>() : nullptr;
}

void UCustomNavigationWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	WorldLifetimeId = CustomNavigationPrivate::GNextWorldLifetimeId.fetch_add(1);
	Executor = FCustomNavBuildExecutor::MakeDefault();
	Completions = MakeShared<FCustomNavBuildCompletionQueue, ESPMode::ThreadSafe>();
	PathQuery = MakeShared<FCustomNavPathQuery>();
	bClosing = false;
	OriginShiftHandle = FCoreDelegates::PostWorldOriginOffset.AddUObject(this, &UCustomNavigationWorldSubsystem::OnWorldOriginShifted);
}

void UCustomNavigationWorldSubsystem::Deinitialize()
{
	bClosing = true;
	FCoreDelegates::PostWorldOriginOffset.Remove(OriginShiftHandle);
	OriginShiftHandle.Reset();

	// Running jobs keep their own copy of the snapshot and their own reference to the completion queue; cancel them.
	// Dropping our reference means their results are never read and die with the job.
	for (TPair<FCustomNavRegionKey, FRegionRecord>& Pair : Regions)
	{
		if (Pair.Value.RunningCancellation.IsValid())
		{
			Pair.Value.RunningCancellation->Cancel();
		}
	}
	if (TickerHandle.IsValid())
	{
		FTSTicker::RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}
	Completions.Reset();
	PathQuery.Reset();
	Regions.Empty();
	PendingQueue.Empty();
	DeferredQueue.Empty();
	Providers.Empty();
	ActiveRequestId = 0;
	ActiveKey = FCustomNavRegionKey();
	OnRegionBuildFinished.Clear();
	OnRegionMeshInvalidated.Clear();

	Super::Deinitialize();
}

bool UCustomNavigationWorldSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::Editor;
}

// --- Providers ---

FCustomNavGeometryProviderHandle UCustomNavigationWorldSubsystem::RegisterGeometryProvider(TSharedRef<ICustomNavGeometryProvider> Provider, int32 Priority)
{
	check(IsInGameThread());
	if (bClosing)
	{
		return FCustomNavGeometryProviderHandle();
	}

	FProviderEntry& Entry = Providers.AddDefaulted_GetRef();
	Entry.Handle.Id = NextProviderId++;
	Entry.Provider = Provider;
	Entry.Priority = Priority;
	Entry.RegistrationOrder = Entry.Handle.Id;
	++RegistryGeneration;

	// Invalidation listeners can modify the provider array.
	const FCustomNavGeometryProviderHandle Handle = Entry.Handle;
	UE_LOG(LogCustomNavigation, Verbose, TEXT("Registered provider %s (priority %d)"), *Provider->GetDebugName(), Priority);
	InvalidateAllInternal(EDirtyReason::Inputs);
	return Handle;
}

void UCustomNavigationWorldSubsystem::UnregisterGeometryProvider(FCustomNavGeometryProviderHandle Handle)
{
	check(IsInGameThread());
	if (!Handle.IsValid() || bClosing)
	{
		return;
	}
	const int32 Removed = Providers.RemoveAll([Handle](const FProviderEntry& Entry) { return Entry.Handle == Handle; });
	if (Removed > 0)
	{
		++RegistryGeneration;
		InvalidateAllInternal(EDirtyReason::Inputs);
	}
}

// --- Invalidation ---

void UCustomNavigationWorldSubsystem::InvalidateGeometry(const FBox& Bounds)
{
	check(IsInGameThread());
	if (bClosing || !Bounds.IsValid)
	{
		return;
	}
	TArray<FCustomNavRegionKey> Invalidated;
	for (TPair<FCustomNavRegionKey, FRegionRecord>& Pair : Regions)
	{
		FRegionRecord& Record = Pair.Value;
		if (!IsAffectedBy(Record, Bounds))
		{
			continue;
		}
		if (HasCurrentPathMesh(Record))
		{
			Invalidated.Add(Pair.Key);
		}
		MarkDirty(Record);
		if (Record.Tiles.IsValid())
		{
			MarkTilesDirty(Record, Record.Tiles->GetGrid().FindTilesOverlapping(Bounds));
		}
	}
	for (const FCustomNavRegionKey& Key : Invalidated)
	{
		NotifyMeshInvalidated(Key);
	}
}

void UCustomNavigationWorldSubsystem::InvalidateAll()
{
	check(IsInGameThread());
	InvalidateAllInternal(EDirtyReason::Geometry);
}

void UCustomNavigationWorldSubsystem::InvalidateAllInternal(EDirtyReason Reason)
{
	if (bClosing)
	{
		return;
	}
	TArray<FCustomNavRegionKey> Invalidated;
	for (TPair<FCustomNavRegionKey, FRegionRecord>& Pair : Regions)
	{
		if (HasCurrentPathMesh(Pair.Value))
		{
			Invalidated.Add(Pair.Key);
		}
		MarkDirty(Pair.Value, Reason);
		// An input change has already reset every tile.
		if (Reason == EDirtyReason::Geometry && Pair.Value.Tiles.IsValid())
		{
			MarkTilesDirty(Pair.Value, Pair.Value.Tiles->GetGrid().GetAllTiles());
		}
	}
	for (const FCustomNavRegionKey& Key : Invalidated)
	{
		NotifyMeshInvalidated(Key);
	}
}

bool UCustomNavigationWorldSubsystem::HasCurrentPathMesh(const FRegionRecord& Record)
{
	return Record.Published.IsValid() && Record.PublishedRevision == Record.DesiredRevision
		&& Record.Published->DetourMesh.IsValid();
}

void UCustomNavigationWorldSubsystem::NotifyMeshInvalidated(const FCustomNavRegionKey Key)
{
	// An earlier callback in this batch may already have published a replacement.
	if (!bClosing && !FindQueryableMesh(Key).IsValid())
	{
		OnRegionMeshInvalidated.Broadcast(Key);
	}
}

void UCustomNavigationWorldSubsystem::MarkDirty(FRegionRecord& Record, EDirtyReason Reason)
{
	const double Time = Now();
	++Record.DesiredRevision;
	if (!Record.bPending)
	{
		Record.FirstDirtyTime = Time;
	}
	Record.LastDirtyTime = Time;
	Record.bPending = true;
	if (!Record.OldestUnpublishedChangeTime.IsSet())
	{
		Record.OldestUnpublishedChangeTime = Time;
	}

	// A running job is now building an obsolete revision. Normally stop it early (its completion will be discarded),
	// but not when only geometry keeps changing and the region has gone too long without any update: then let it
	// finish and publish it as stale. Any other input change makes its result wrong, not just old.
	if (Reason == EDirtyReason::Inputs)
	{
		++Record.InputGeneration;
		Record.bRunningProtected = false;
		if (Record.RunningCancellation.IsValid())
		{
			Record.RunningCancellation->Cancel();
		}
		ResetTiles(Record);
	}
	// In a tiled region a geometry change cancels only a running tile it touches (MarkTilesDirty): the results of the
	// other tiles stay valid for the batch.
	else if (!Record.Tiles.IsValid() && Record.RunningCancellation.IsValid() && !Record.bRunningProtected)
	{
		// A job collected before an input change stays unprotected, even if its result is already waiting in the queue.
		if (Policy.bPublishStaleUnderChurn && Record.RunningInputGeneration == Record.InputGeneration && IsStarving(Record, Time))
		{
			Record.bRunningProtected = true;
		}
		else
		{
			Record.RunningCancellation->Cancel();
		}
	}
	EnqueuePending(Record.Key);
}

void UCustomNavigationWorldSubsystem::EnqueuePending(const FCustomNavRegionKey& Key)
{
	FRegionRecord* Record = Regions.Find(Key);
	if (!Record || PendingQueue.Contains(Key) || DeferredQueue.Contains(Key))
	{
		// Already queued: it keeps its place, so repeated changes cannot push it to the back.
		EnsureTicker();
		return;
	}
	if (Policy.MaxPendingRegions > 0 && PendingQueue.Num() >= Policy.MaxPendingRegions)
	{
		Record->bDeferred = true;
		DeferredQueue.Add(Key);
		UE_LOG(LogCustomNavigation, Verbose, TEXT("Region %s deferred: %d regions already pending (limit %d)"),
		       *Key.ToString(), PendingQueue.Num(), Policy.MaxPendingRegions);
	}
	else
	{
		Record->bDeferred = false;
		PendingQueue.Add(Key);
	}
	EnsureTicker();
}

void UCustomNavigationWorldSubsystem::PromoteDeferred()
{
	while (DeferredQueue.Num() > 0 && (Policy.MaxPendingRegions <= 0 || PendingQueue.Num() < Policy.MaxPendingRegions))
	{
		const FCustomNavRegionKey Key = DeferredQueue[0];
		DeferredQueue.RemoveAt(0);
		if (FRegionRecord* Record = Regions.Find(Key))
		{
			Record->bDeferred = false;
			if (Record->bPending)
			{
				PendingQueue.Add(Key);
			}
		}
	}
}

double UCustomNavigationWorldSubsystem::Now() const
{
	return Clock ? Clock() : FPlatformTime::Seconds();
}

bool UCustomNavigationWorldSubsystem::IsDue(const FRegionRecord& Record, double Time) const
{
	return Time - Record.LastDirtyTime >= Policy.DebounceSeconds
		|| Time - Record.FirstDirtyTime >= Policy.MaxLatencySeconds || IsTileBatchDue(Record, Time);
}

bool UCustomNavigationWorldSubsystem::IsStarving(const FRegionRecord& Record, double Time) const
{
	return Record.OldestUnpublishedChangeTime.IsSet() && Time - Record.OldestUnpublishedChangeTime.GetValue() >= Policy.MaxLatencySeconds;
}

void UCustomNavigationWorldSubsystem::SetSchedulingPolicy(const FCustomNavSchedulingPolicy& InPolicy)
{
	check(IsInGameThread());
	Policy = InPolicy;
	Policy.DebounceSeconds = FMath::Max(0.0, Policy.DebounceSeconds);
	Policy.MaxLatencySeconds = FMath::Max(0.0, Policy.MaxLatencySeconds);
	Policy.MaxPendingRegions = FMath::Max(0, Policy.MaxPendingRegions);
	PromoteDeferred();
}

void UCustomNavigationWorldSubsystem::EnsureTicker()
{
	if (bAutoSchedule && !bClosing && !TickerHandle.IsValid())
	{
		TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UCustomNavigationWorldSubsystem::TickScheduler));
	}
}

bool UCustomNavigationWorldSubsystem::TickScheduler(float DeltaTime)
{
	if (!bAutoSchedule || bClosing)
	{
		TickerHandle.Reset();
		return false;
	}
	// Apply results first: that frees the build slot, so the next pending region starts in the same tick.
	const float BudgetMs = CustomNavigationPrivate::GCompletionBudgetMs;
	ProcessCompletedBuilds(BudgetMs > 0.f ? BudgetMs / 1000.0 : -1.0);
	if (bClosing)
	{
		TickerHandle.Reset();
		return false;
	}
	FlushPendingBuilds();

	// Keep ticking while there is anything to start, to wait for, or to apply; new requests re-arm the ticker.
	if (PendingQueue.Num() == 0 && DeferredQueue.Num() == 0 && ActiveRequestId == 0 && !HasUndrainedResults())
	{
		TickerHandle.Reset();
		return false;
	}
	return true;
}

bool UCustomNavigationWorldSubsystem::HasUndrainedResults() const
{
	return Completions.IsValid() && !Completions->Results.IsEmpty();
}

int32 UCustomNavigationWorldSubsystem::ProcessCompletedBuilds(double BudgetSeconds)
{
	check(IsInGameThread());
	const double StartTime = FPlatformTime::Seconds();
	int32 Count = 0;
	FCustomNavBuildResult Result;
	// Re-check the queue each time: a listener may tear the subsystem down (Deinitialize drops the queue).
	while (!bClosing && Completions.IsValid() && Completions->Results.Dequeue(Result))
	{
		OnBuildCompleted(MoveTemp(Result));
		Result = FCustomNavBuildResult();
		++Count;
		if (BudgetSeconds >= 0.0 && FPlatformTime::Seconds() - StartTime >= BudgetSeconds)
		{
			break; // the rest waits for the next tick
		}
	}
	return Count;
}

// --- Builds ---

uint64 UCustomNavigationWorldSubsystem::RequestRegionBuild(const FCustomNavRegionRequest& Request)
{
	check(IsInGameThread());
	if (bClosing)
	{
		return 0;
	}
	if (Request.Key.RegionId.IsNone())
	{
		UE_LOG(LogCustomNavigation, Warning, TEXT("RequestRegionBuild: RegionId must not be None"));
		return 0;
	}

	FRegionRecord* Existing = Regions.Find(Request.Key);
	if (Existing && Existing->WorldBounds == Request.WorldBounds && Existing->Settings.Equals(Request.Settings))
	{
		const bool bInProgress = Existing->bPending || Existing->RunningRequestId != 0;
		const bool bReady = Existing->Published.IsValid() && Existing->PublishedRevision == Existing->DesiredRevision;
		if (bInProgress || bReady)
		{
			// Identical request: share the existing build/result.
			return Existing->DesiredRevision;
		}
		// Identical request after a failure (or never built): retry.
		if (Existing->Tiles.IsValid())
		{
			return RetryTiles(*Existing);
		}
	}

	FRegionRecord& Record = Existing ? *Existing : Regions.Add(Request.Key);
	if (!Existing)
	{
		Record.InstanceId = NextRegionInstanceId++;
	}
	Record.Key = Request.Key;
	Record.WorldBounds = Request.WorldBounds;
	Record.Settings = Request.Settings;
	const bool bHadCurrentMesh = HasCurrentPathMesh(Record);
	MarkDirty(Record, EDirtyReason::Inputs);
	const uint64 Revision = Record.DesiredRevision;
	if (bHadCurrentMesh)
	{
		NotifyMeshInvalidated(Request.Key);
	}
	return Revision;
}

void UCustomNavigationWorldSubsystem::RemoveRegion(const FCustomNavRegionKey& Key)
{
	check(IsInGameThread());
	bool bHadCurrentMesh = false;
	if (FRegionRecord* Record = Regions.Find(Key))
	{
		bHadCurrentMesh = HasCurrentPathMesh(*Record);
		if (Record->RunningCancellation.IsValid())
		{
			Record->RunningCancellation->Cancel();
		}
		// If its job is the active one, the slot stays busy until the (discarded) completion arrives.
		Regions.Remove(Key);
	}
	PendingQueue.Remove(Key);
	DeferredQueue.Remove(Key);
	PromoteDeferred();
	if (bHadCurrentMesh)
	{
		NotifyMeshInvalidated(Key);
	}
}

FCustomNavRegionStatus UCustomNavigationWorldSubsystem::GetRegionStatus(const FCustomNavRegionKey& Key) const
{
	if (const FRegionRecord* Record = Regions.Find(Key))
	{
		return MakeStatus(*Record);
	}
	FCustomNavRegionStatus Status;
	Status.Key = Key;
	return Status;
}

TArray<FCustomNavRegionKey> UCustomNavigationWorldSubsystem::GetRegionKeys() const
{
	TArray<FCustomNavRegionKey> Keys;
	Regions.GetKeys(Keys);
	return Keys;
}

FCustomNavRegionMeshPtr UCustomNavigationWorldSubsystem::GetPublishedRegion(const FCustomNavRegionKey& Key, bool bAllowStale) const
{
	const FRegionRecord* Record = Regions.Find(Key);
	if (!Record || !Record->Published.IsValid())
	{
		return nullptr;
	}
	if (!bAllowStale && Record->PublishedRevision != Record->DesiredRevision)
	{
		return nullptr;
	}
	return Record->Published;
}

void UCustomNavigationWorldSubsystem::FlushPendingBuilds()
{
	check(IsInGameThread());
	if (bFlushing)
	{
		// Called from a provider or an OnRegionBuildFinished listener inside a pass: that pass owns the build slot and
		// continues on its own, and anything it does not start waits for the next tick. Recursion could otherwise grow
		// without bound when a listener keeps retrying a region that fails synchronously.
		return;
	}
	TGuardValue<bool> FlushGuard(bFlushing, true);
	// Each region is tried at most once per pass. A region invalidated during its own collection is queued again
	// and waits for the next pass, so a provider that always invalidates cannot keep the game thread in this loop.
	TSet<FCustomNavRegionKey, DefaultKeyFuncs<FCustomNavRegionKey>, TInlineSetAllocator<8>> Attempted;
	while (!bClosing && ActiveRequestId == 0)
	{
		PromoteDeferred();

		// The oldest queued region that is due goes first; one still inside its debounce window does not block others.
		const double Time = Now();
		int32 DueIndex = INDEX_NONE;
		for (int32 Index = 0; Index < PendingQueue.Num(); ++Index)
		{
			const FRegionRecord* Record = Regions.Find(PendingQueue[Index]);
			if (!Record || !Record->bPending)
			{
				PendingQueue.RemoveAt(Index--);
				continue;
			}
			if (!Attempted.Contains(PendingQueue[Index]) && IsDue(*Record, Time))
			{
				DueIndex = Index;
				break;
			}
		}
		if (DueIndex == INDEX_NONE)
		{
			break;
		}
		const FCustomNavRegionKey Key = PendingQueue[DueIndex];
		PendingQueue.RemoveAt(DueIndex);
		// The freed slot goes to the oldest deferred region right away, so its state reads Pending, not Deferred.
		PromoteDeferred();
		Attempted.Add(Key);
		TryStartBuild(Key);
	}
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

bool UCustomNavigationWorldSubsystem::CollectGeometry(const FCustomNavGeometryRequest& Request,
	FCustomNavGeometryCollector& Collector, FCustomNavDiagnostics& Diagnostics, bool& bOutDynamicUnsupported)
{
	using namespace CustomNavigationPrivate;

	TArray<FProviderEntry> Ordered = Providers;
	Ordered.StableSort([](const FProviderEntry& A, const FProviderEntry& B)
	{
		return A.Priority != B.Priority ? A.Priority > B.Priority : A.RegistrationOrder < B.RegistrationOrder;
	});

	bool bCollectFailed = false;
	bOutDynamicUnsupported = false;
	for (const FProviderEntry& Entry : Ordered)
	{
		const FString Name = Entry.Provider->GetDebugName();
		if (!Entry.Provider->ReportsGeometryChanges())
		{
			// Even a provider with nothing in this region could add geometry here later without telling us.
			bOutDynamicUnsupported = true;
			Diagnostics.Warning(ECustomNavDiagnosticCode::ProviderChangesNotReported, StageCollectName,
			                    TEXT("Provider does not report geometry changes; the result is valid for static geometry only"), Name);
		}
		Collector.SetCurrentProvider(Name, Entry.Priority);
		if (Entry.Provider->CollectGeometry(Request, Collector, Diagnostics) == ECustomNavCollectStatus::Failed)
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::ProviderFailed, StageCollectName, TEXT("Provider failed to collect geometry"), Name);
			bCollectFailed = true;
		}
	}
	bCollectFailed |= Collector.HasConflict();
	return !bCollectFailed;
}

FCustomNavCollectionStamp UCustomNavigationWorldSubsystem::MakeCollectionStamp(const FRegionRecord& Record) const
{
	FCustomNavCollectionStamp Stamp;
	Stamp.Key = Record.Key;
	Stamp.InstanceId = Record.InstanceId;
	Stamp.DesiredRevision = Record.DesiredRevision;
	Stamp.OriginGeneration = OriginGeneration;
	Stamp.InputGeneration = Record.InputGeneration;
	Stamp.RegistryGeneration = RegistryGeneration;
	return Stamp;
}

UCustomNavigationWorldSubsystem::FRegionRecord* UCustomNavigationWorldSubsystem::FindCollectedRecord(
	const FCustomNavCollectionStamp& Stamp, FCustomNavDiagnostics& Diagnostics)
{
	// Providers may have removed the region, re-created it under the same key (same revision numbers, other bounds),
	// changed it, or the world frame may have moved: then this collection belongs to nothing current.
	FRegionRecord* Record = Regions.Find(Stamp.Key);
	if (!Record || bClosing || Record->InstanceId != Stamp.InstanceId || OriginGeneration != Stamp.OriginGeneration
		|| Record->InputGeneration != Stamp.InputGeneration)
	{
		return nullptr;
	}
	if (RegistryGeneration != Stamp.RegistryGeneration)
	{
		Diagnostics.Warning(ECustomNavDiagnosticCode::RegistryChangedDuringCollection,
			CustomNavigationPrivate::StageCollectName, TEXT("Providers changed during collection; build restarted"));
	}
	if (Record->DesiredRevision != Stamp.DesiredRevision)
	{
		// Something changed while collecting; the region is already queued again.
		return nullptr;
	}
	return Record;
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

void UCustomNavigationWorldSubsystem::OnBuildCompleted(FCustomNavBuildResult&& Result)
{
	check(IsInGameThread());
	const FCustomNavBuildToken& Token = Result.Token;

	if (Token.RequestId == ActiveRequestId)
	{
		ActiveRequestId = 0;
		ActiveKey = FCustomNavRegionKey();
	}

	if (bClosing || Token.WorldLifetimeId != WorldLifetimeId)
	{
		UE_LOG(LogCustomNavigation, Verbose, TEXT("Discard %s: world closing or replaced"), *Token.ToString());
		return;
	}

	FRegionRecord* Record = Regions.Find(Token.Key);
	if (!Record)
	{
		UE_LOG(LogCustomNavigation, Verbose, TEXT("Discard %s: region removed"), *Token.ToString());
		EnsureTicker();
		return;
	}
	if (Token.IsTile())
	{
		OnTileBuildCompleted(*Record, MoveTemp(Result));
		return;
	}

	const bool bIsRunningJob = Record->RunningRequestId == Token.RequestId;
	FCustomNavDiagnostics CollectDiagnostics;
	bool bWasProtected = false;
	bool bDynamicUnsupported = false;
	if (bIsRunningJob)
	{
		Record->RunningRequestId = 0;
		Record->RunningCancellation.Reset();
		CollectDiagnostics = MoveTemp(Record->RunningCollectDiagnostics);
		Record->RunningCollectDiagnostics = FCustomNavDiagnostics();
		bWasProtected = Record->bRunningProtected;
		Record->bRunningProtected = false;
		bDynamicUnsupported = Record->bRunningDynamicUnsupported;
	}

	// Built from this region record, with its current inputs, in the current world frame. Checked for every result,
	// because an input change cannot cancel a job whose result is already queued.
	const bool bSameInputs = Token.RegionInstanceId == Record->InstanceId && Token.OriginGeneration == OriginGeneration
		&& Token.InputGeneration == Record->InputGeneration;

	// Starvation guard: an obsolete but successful build of a region whose geometry has been changing for too long
	// replaces an older published mesh, flagged stale. Protection is dropped (and the job cancelled) as soon as
	// anything but provider geometry changes, so only builds that were correct for an older geometry state qualify.
	// Consumers asking for current data still get nothing until the newest revision is built; those that accept stale
	// data get progressively fresher meshes instead of none.
	const bool bObsolete = Token.DesiredRevision != Record->DesiredRevision;
	const uint64 PublishedRevisionNow = Record->Published.IsValid() ? Record->PublishedRevision : 0;
	if (bIsRunningJob && bSameInputs && bObsolete && bWasProtected && Policy.bPublishStaleUnderChurn
		&& Result.Status == ECustomNavBuildStatus::Success && Result.Mesh.IsValid() && Token.DesiredRevision > PublishedRevisionNow)
	{
		CollectDiagnostics.Append(Result.Diagnostics);
		CollectDiagnostics.Warning(ECustomNavDiagnosticCode::PublishedUnderChurn, CustomNavigationPrivate::StageScheduleName, FString::Printf(
			TEXT("Region kept changing for over %.2f s; published revision %llu as stale while revision %llu is pending"),
			Policy.MaxLatencySeconds, Token.DesiredRevision, Record->DesiredRevision));
		Record->Published = Result.Mesh;
		Record->PublishedRevision = Token.DesiredRevision;
		Record->bPublishedDynamicUnsupported = bDynamicUnsupported;
		Record->LastOutcome = Result.Status;
		Record->LastOutcomeRevision = Token.DesiredRevision;
		Record->LastDiagnostics = MoveTemp(CollectDiagnostics);
		// Everything changed after collection started is still missing from the mesh.
		Record->OldestUnpublishedChangeTime = Record->RunningDispatchTime;
		UE_LOG(LogCustomNavigation, Log, TEXT("Region %s under churn: published rev %llu as stale (desired %llu)"),
		       *Token.Key.ToString(), Token.DesiredRevision, Record->DesiredRevision);

		const FCustomNavRegionKey Key = Record->Key;
		const FCustomNavRegionStatus Status = MakeStatus(*Record);
		if (Record->bPending)
		{
			EnqueuePending(Key);
		}
		Record = nullptr; // listeners may modify the region map
		OnRegionBuildFinished.Broadcast(Key, Status);
		return;
	}

	if (!bIsRunningJob || !bSameInputs || bObsolete || Result.Status == ECustomNavBuildStatus::Cancelled)
	{
		++Record->DiscardedCompletions;
		UE_LOG(LogCustomNavigation, Verbose, TEXT("Discard %s: obsolete (desired revision is %llu)"), *Token.ToString(), Record->DesiredRevision);
		if (Record->bPending)
		{
			EnqueuePending(Record->Key);
		}
		return;
	}

	CollectDiagnostics.Append(Result.Diagnostics);
	Record->LastOutcome = Result.Status;
	Record->LastOutcomeRevision = Token.DesiredRevision;
	Record->LastDiagnostics = MoveTemp(CollectDiagnostics);
	// The desired revision has a final outcome: nothing is waiting any more.
	Record->OldestUnpublishedChangeTime.Reset();

	if (Result.Status == ECustomNavBuildStatus::Success && Result.Mesh.IsValid())
	{
		Record->Published = Result.Mesh;
		Record->PublishedRevision = Token.DesiredRevision;
		Record->bPublishedDynamicUnsupported = bDynamicUnsupported;
		UE_LOG(LogCustomNavigation, Log, TEXT("Built region %s rev %llu: %d polys, %d detail tris in %.2f ms"),
		       *Token.Key.ToString(), Token.DesiredRevision, Result.Mesh->NumPolygons(), Result.Mesh->DetailTriangles.Num() / 3, Result.TotalBuildMs);
	}
	else
	{
		const FCustomNavDiagnostic* FirstError = Record->LastDiagnostics.FirstError();
		UE_LOG(LogCustomNavigation, Warning, TEXT("Build of region %s rev %llu finished with %s%s%s"),
		       *Token.Key.ToString(), Token.DesiredRevision, *UEnum::GetValueAsString(Result.Status),
		       FirstError ? TEXT(": ") : TEXT(""), FirstError ? *FirstError->ToString() : TEXT(""));
	}

	const FCustomNavRegionKey Key = Record->Key;
	const FCustomNavRegionStatus Status = MakeStatus(*Record);
	Record = nullptr; // listeners may modify the region map

	OnRegionBuildFinished.Broadcast(Key, Status);

	if (PendingQueue.Num() > 0)
	{
		EnsureTicker();
	}
}

void UCustomNavigationWorldSubsystem::OnWorldOriginShifted(UWorld* InWorld, FIntVector OldOrigin, FIntVector NewOrigin)
{
	if (InWorld && InWorld == GetWorld())
	{
		// UWorld::SetNewWorldOrigin adds (old - new) to every position.
		ApplyWorldOriginShift(FVector(OldOrigin - NewOrigin));
	}
}

void UCustomNavigationWorldSubsystem::ApplyWorldOriginShift(const FVector& Offset)
{
	check(IsInGameThread());
	if (bClosing || Offset.IsZero())
	{
		return;
	}
	// No collection until every provider has moved its geometry: a FlushPendingBuilds from a provider callback below
	// returns at once, and the regions it queued are built on the next scheduler pass.
	TGuardValue<bool> FlushGuard(bFlushing, true);
	// Completions dispatched before this point carry the old generation and are discarded.
	++OriginGeneration;
	// Regions move first. A provider callback may then request a region with bounds that are already in the new
	// frame; those are stored as they are and never shifted a second time.
	TArray<FCustomNavRegionKey> Invalidated;
	for (TPair<FCustomNavRegionKey, FRegionRecord>& Pair : Regions)
	{
		FRegionRecord& Record = Pair.Value;
		if (HasCurrentPathMesh(Record))
		{
			Invalidated.Add(Pair.Key);
		}
		if (Record.WorldBounds.IsValid)
		{
			Record.WorldBounds = Record.WorldBounds.ShiftBy(Offset);
		}
		// Published meshes are in the old frame: never hand them out, not even as stale.
		Record.Published.Reset();
		Record.PublishedRevision = 0;
		Record.bPublishedDynamicUnsupported = false;
		MarkDirty(Record, EDirtyReason::Inputs);
	}
	// Providers that keep world-space geometry move it before the rebuild collects it.
	// A copy: a provider may unregister itself in response. The same instance may be registered under several
	// handles; it is shifted once, or its geometry would move by a multiple of the offset.
	const TArray<FProviderEntry> ProvidersToShift = Providers;
	TSet<const ICustomNavGeometryProvider*> ShiftedProviders;
	ShiftedProviders.Reserve(ProvidersToShift.Num());
	for (const FProviderEntry& Entry : ProvidersToShift)
	{
		bool bAlreadyShifted = false;
		ShiftedProviders.Add(Entry.Provider.Get(), &bAlreadyShifted);
		if (!bAlreadyShifted)
		{
			Entry.Provider->ApplyWorldOriginShift(Offset);
		}
	}
	for (const FCustomNavRegionKey& Key : Invalidated)
	{
		NotifyMeshInvalidated(Key);
	}
	UE_LOG(LogCustomNavigation, Log, TEXT("World origin shifted by %s: %d regions moved and rebuilding"), *Offset.ToString(), Regions.Num());
}

void UCustomNavigationWorldSubsystem::FinishWithoutWorker(FRegionRecord& Record, ECustomNavBuildStatus Status, FCustomNavDiagnostics&& Diagnostics)
{
	Record.LastOutcome = Status;
	Record.LastOutcomeRevision = Record.DesiredRevision;
	Record.LastDiagnostics = MoveTemp(Diagnostics);
	Record.OldestUnpublishedChangeTime.Reset();

	const FCustomNavDiagnostic* FirstError = Record.LastDiagnostics.FirstError();
	UE_LOG(LogCustomNavigation, Warning, TEXT("Region %s rev %llu not built: %s%s%s"),
	       *Record.Key.ToString(), Record.DesiredRevision, *UEnum::GetValueAsString(Status),
	       FirstError ? TEXT(": ") : TEXT(""), FirstError ? *FirstError->ToString() : TEXT(""));

	const FCustomNavRegionKey Key = Record.Key;
	const FCustomNavRegionStatus RegionStatus = MakeStatus(Record);
	OnRegionBuildFinished.Broadcast(Key, RegionStatus);
}

FCustomNavRegionStatus UCustomNavigationWorldSubsystem::MakeStatus(const FRegionRecord& Record) const
{
	FCustomNavRegionStatus Status;
	Status.Key = Record.Key;
	Status.State = ComputeState(Record);
	Status.LastOutcome = Record.LastOutcome;
	Status.DesiredRevision = Record.DesiredRevision;
	Status.PublishedRevision = Record.Published.IsValid() ? Record.PublishedRevision : 0;
	Status.bPublishedIsStale = Record.Published.IsValid() && Record.PublishedRevision != Record.DesiredRevision;
	Status.LastDiagnostics = Record.LastDiagnostics;
	Status.DiscardedCompletions = Record.DiscardedCompletions;
	Status.bDynamicCorrectnessUnsupported = Record.Published.IsValid() && Record.bPublishedDynamicUnsupported;
	if (Record.Tiles.IsValid())
	{
		Status.DirtyTiles = Record.Tiles->GetDirtyTiles();
		Status.TilesBaked = Record.Tiles->GetTilesBaked();
		Status.TileCacheBytes = Record.Tiles->GetCacheBytes();
	}
	return Status;
}

ECustomNavRegionState UCustomNavigationWorldSubsystem::ComputeState(const FRegionRecord& Record) const
{
	if (Record.bPending)
	{
		return Record.bDeferred ? ECustomNavRegionState::Deferred : ECustomNavRegionState::Pending;
	}
	if (Record.RunningRequestId != 0)
	{
		return ECustomNavRegionState::Building;
	}
	if (Record.Published.IsValid() && Record.PublishedRevision == Record.DesiredRevision)
	{
		return ECustomNavRegionState::Ready;
	}
	if (Record.LastOutcomeRevision == Record.DesiredRevision && Record.LastOutcome != ECustomNavBuildStatus::None
		&& Record.LastOutcome != ECustomNavBuildStatus::Success)
	{
		return ECustomNavRegionState::Failed;
	}
	return ECustomNavRegionState::Idle;
}

void UCustomNavigationWorldSubsystem::SetBuildExecutorForTesting(TSharedPtr<FCustomNavBuildExecutor, ESPMode::ThreadSafe> InExecutor)
{
	check(IsInGameThread());
	Executor = InExecutor.IsValid() ? InExecutor : TSharedPtr<FCustomNavBuildExecutor, ESPMode::ThreadSafe>(FCustomNavBuildExecutor::MakeDefault());
}
