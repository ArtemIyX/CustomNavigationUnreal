// Created by Stalker7274

#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Build/CustomNavigationTiledRegion.h"
#include "Data/Struct/CustomNavigationBuildCompletionQueue.h"
#include "Data/Struct/CustomNavigationCancellation.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"

namespace CustomNavigationPrivate
{
	static float GCompletionBudgetMs = 1.0f;
	static FAutoConsoleVariableRef CVarCompletionBudgetMs(
		TEXT("CustomNav.CompletionBudgetMs"),
		GCompletionBudgetMs,
		TEXT("Game-thread time per tick for applying finished navmesh builds, per world. At least one result is always applied. <= 0: no limit."),
		ECVF_Default);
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
