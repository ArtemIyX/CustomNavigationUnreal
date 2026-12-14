// Created by Stalker7274

#include "Data/Struct/CustomNavigationBuildTurn.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "Misc/ScopeLock.h"

bool FCustomNavRuntimeState::BeginBuildTurn(FCustomNavBuildTurn& OutTurn)
{
	const FScopeLock ScopeLock(&Lock);
	if (BuildOrder.IsEmpty())
	{
		return false;
	}
	const FCustomNavRegionKey Key = BuildOrder[0];
	BuildOrder.RemoveAt(0);
	FCustomNavRuntimeRegion& Region = Regions.FindChecked(Key);
	check(Region.BuildId != FCustomNavRequestHandle::InvalidId);
	OutTurn.Request = Region.Request;
	OutTurn.RegionInstanceId = Region.InstanceId;
	OutTurn.CoordinateFrame = Region.CoordinateFrame;
	OutTurn.Revision = Region.Revision;
	OutTurn.BuildId = Region.BuildId;
	OutTurn.Pending = MoveTemp(Region.Pending);
	Region.Pending = FCustomNavPendingInput();
	OutTurn.Geometry = Region.Geometry;
	OutTurn.Build = Region.Build;
	return true;
}

TSharedPtr<FCustomNavCancellation, ESPMode::ThreadSafe> FCustomNavRuntimeState::BeginBake(
	const FCustomNavBuildTurn& Turn, const FIntPoint& Coord)
{
	const TSharedRef<FCustomNavCancellation, ESPMode::ThreadSafe> Cancellation =
		MakeShared<FCustomNavCancellation, ESPMode::ThreadSafe>();
	const FScopeLock ScopeLock(&Lock);
	FCustomNavRuntimeRegion* const Region = FindTurnRegion(Turn);
	if (Region == nullptr)
	{
		return nullptr;
	}
	Region->RunningBake.Coord = Coord;
	Region->RunningBake.Cancellation = Cancellation;
	return Cancellation;
}

void FCustomNavRuntimeState::ReleaseGeometry(FCustomNavBuildTurn& Turn)
{
	// Both references are dropped when the function returns, after the lock.
	const FCustomNavGeometryLeasePtr TurnGeometry = MoveTemp(Turn.Geometry);
	FCustomNavGeometryLeasePtr RegionGeometry;
	const FScopeLock ScopeLock(&Lock);
	FCustomNavRuntimeRegion* const Region = FindTurnRegion(Turn);
	if (Region != nullptr)
	{
		RegionGeometry = MoveTemp(Region->Geometry);
	}
}

bool FCustomNavRuntimeState::FinishBuild(const FCustomNavBuildTurn& Turn, const FCustomNavBuildOutcome& Outcome)
{
	const FScopeLock ScopeLock(&Lock);
	FCustomNavRuntimeRegion* const Region = FindTurnRegion(Turn);
	if (Region == nullptr)
	{
		return false;
	}
	ResolveBuild(*Region, Outcome.Status, Outcome.Diagnostics);
	Region->Outcome = Outcome;
	return true;
}

void FCustomNavRuntimeState::EndBuildTurn(const FCustomNavBuildTurn& Turn)
{
	const FScopeLock ScopeLock(&Lock);
	FCustomNavRuntimeRegion* const Region = FindInstance(Turn.Request.Key, Turn.RegionInstanceId);
	if (Region == nullptr)
	{
		return;
	}
	Region->RunningBake = FCustomNavRunningBake();
	const bool bIsWaiting = BuildOrder.Contains(Turn.Request.Key);
	if (Region->BuildId != FCustomNavRequestHandle::InvalidId && !bIsWaiting)
	{
		BuildOrder.Insert(Turn.Request.Key, 0);
	}
}

void FCustomNavRuntimeState::CollectBuilds(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavBuildCompletion>& OutCompletions)
{
	int32 NumPending = 0;
	const FScopeLock ScopeLock(&Lock);
	for (int32 Index = 0; Index < InOutHandles.Num(); ++Index)
	{
		const FCustomNavRequestHandle Handle = InOutHandles[Index];
		const FCustomNavBuildRecord* const Record = Builds.Find(Handle.Id);
		if (Record == nullptr)
		{
			continue;
		}
		if (Record->bIsFinished)
		{
			OutCompletions.Add(TakeBuild(Handle));
			continue;
		}
		InOutHandles[NumPending] = Handle;
		++NumPending;
	}
	InOutHandles.SetNum(NumPending, EAllowShrinking::No);
}

FCustomNavRuntimeRegion* FCustomNavRuntimeState::FindTurnRegion(const FCustomNavBuildTurn& Turn)
{
	FCustomNavRuntimeRegion* const Region = FindInstance(Turn.Request.Key, Turn.RegionInstanceId);
	return Region != nullptr && Region->BuildId == Turn.BuildId ? Region : nullptr;
}

FCustomNavBuildCompletion FCustomNavRuntimeState::TakeBuild(const FCustomNavRequestHandle& Handle)
{
	const FCustomNavBuildRecord Record = Builds.Take(Handle.Id);
	FCustomNavBuildCompletion Completion;
	Completion.Handle = Handle;
	Completion.Key = Record.Key;
	Completion.Status = Record.Status;
	Completion.Revision = Record.Revision;
	Completion.Diagnostics = Record.Diagnostics;
	Completion.bIsCurrent = IsCurrent(Record.Key, Record.RegionInstanceId, Record.Revision);
	return Completion;
}
