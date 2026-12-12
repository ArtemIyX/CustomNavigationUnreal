// Created by Stalker7274

#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Query/CustomNavigationPathQuery.h"
#include "Data/Struct/CustomNavigationBuildCompletionQueue.h"
#include "Data/Struct/CustomNavigationCancellation.h"
#include "Engine/World.h"
#include "Misc/CoreDelegates.h"
#include <atomic>

#include UE_INLINE_GENERATED_CPP_BY_NAME(CustomNavigationWorldSubsystem)

namespace CustomNavigationPrivate
{
	static std::atomic<uint64> GNextWorldLifetimeId{1};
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
