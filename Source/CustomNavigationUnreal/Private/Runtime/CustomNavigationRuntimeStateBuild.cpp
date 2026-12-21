// Created by Stalker7274

#include "Data/Struct/CustomNavigationBuildCompletion.h"
#include "Data/Struct/CustomNavigationBuildTurn.h"
#include "Query/CustomNavigationDetourMesh.h"
#include "Runtime/CustomNavigationRuntimeProbe.h"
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
	Region.PreparationCancellation = MakeShared<FCustomNavCancellation, ESPMode::ThreadSafe>();
	OutTurn.PreparationCancellation = Region.PreparationCancellation;
	OutTurn.Geometry = Region.Geometry;
	OutTurn.Build = Region.Build;
	OutTurn.Residency = Region.Residency.Mode;
	OutTurn.Inputs = Region.Residency.Inputs;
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
	// The references are dropped when the function returns, after the lock.
	const FCustomNavGeometryLeasePtr TurnGeometry = MoveTemp(Turn.Geometry);
	const FCustomNavCoordinateInputMapPtr TurnInputs = MoveTemp(Turn.Inputs);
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
	// Measured before the lock: the retained limit needs the size of the mesh once readers are the only holders.
	FCustomNavMeshAllocationSizes MeshBytes;
	if (Outcome.Mesh.IsValid())
	{
		MeshBytes.NativeBytes =
			Outcome.Mesh->DetourMesh.IsValid() ? static_cast<int64>(Outcome.Mesh->DetourMesh->GetAllocatedSize()) : 0;
		MeshBytes.RegionBytes =
			static_cast<int64>(sizeof(FCustomNavRegionMesh) + Outcome.Mesh->GetAllocatedSize()) - MeshBytes.NativeBytes;
	}
	FCustomNavReleasedData Released;
	const FScopeLock ScopeLock(&Lock);
	FCustomNavRuntimeRegion* const Region = FindTurnRegion(Turn);
	if (Region == nullptr)
	{
		return false;
	}
	ResolveBuild(*Region, Outcome.Status, Outcome.Diagnostics);
	RetireMesh(*Region, Released);
	Region->Outcome = Outcome;
	Region->MeshBytes = MeshBytes;
	return true;
}

void FCustomNavRuntimeState::EndBuildTurn(const FCustomNavBuildTurn& Turn, const int64 TileCacheBytes)
{
	const FScopeLock ScopeLock(&Lock);
	FCustomNavRuntimeRegion* const Region = FindInstance(Turn.Request.Key, Turn.RegionInstanceId);
	if (Region == nullptr || Region->Build != Turn.Build)
	{
		return;
	}
	Region->TileCacheBytes = TileCacheBytes;
	Region->PreparationCancellation.Reset();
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
	TArray<FCustomNavBuildCompletion> Block;
	Block.Reserve(FMath::Min(CollectBlockSize, InOutHandles.Num()));
	TSet<FRequestId> CollectedIds;
	for (int32 First = 0; First < InOutHandles.Num();)
	{
		const int32 End = First + FMath::Min(CollectBlockSize, InOutHandles.Num() - First);
		CollectBuildBlock(InOutHandles, First, End, NumPending, Block);
#if WITH_DEV_AUTOMATION_TESTS
		if (ProbeForTesting.IsValid())
		{
			ProbeForTesting->OnCollectionBlockFinished();
		}
#endif
		for (FCustomNavBuildCompletion& Completion : Block)
		{
			if (NumPending > 0)
			{
				CollectedIds.Add(Completion.Handle.Id);
			}
			OutCompletions.Add(MoveTemp(Completion));
		}
		Block.Reset();
		First = End;
	}
	FinalizeCollectedHandles(InOutHandles, NumPending, CollectedIds);
}

void FCustomNavRuntimeState::FinalizeCollectedHandles(
	TArray<FCustomNavRequestHandle>& InOutHandles, const int32 NumPending, const TSet<FRequestId>& CollectedIds)
{
	int32 Kept = NumPending;
	if (!CollectedIds.IsEmpty())
	{
		Kept = 0;
		for (int32 Index = 0; Index < NumPending; ++Index)
		{
			if (!CollectedIds.Contains(InOutHandles[Index].Id))
			{
				InOutHandles[Kept++] = InOutHandles[Index];
			}
		}
	}
	InOutHandles.SetNum(Kept, EAllowShrinking::No);
}

void FCustomNavRuntimeState::CollectBuildBlock(TArray<FCustomNavRequestHandle>& InOutHandles, const int32 First,
	const int32 End, int32& InOutNumPending, TArray<FCustomNavBuildCompletion>& OutCompletions)
{
	const FScopeLock ScopeLock(&Lock);
	for (int32 Index = First; Index < End; ++Index)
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
		InOutHandles[InOutNumPending] = Handle;
		++InOutNumPending;
	}
}

FCustomNavRuntimeRegion* FCustomNavRuntimeState::FindTurnRegion(const FCustomNavBuildTurn& Turn)
{
	FCustomNavRuntimeRegion* const Region = FindInstance(Turn.Request.Key, Turn.RegionInstanceId);
	return Region != nullptr && Region->BuildId == Turn.BuildId ? Region : nullptr;
}

FCustomNavBuildCompletion FCustomNavRuntimeState::TakeBuild(const FCustomNavRequestHandle& Handle)
{
	FCustomNavBuildRecord Record = Builds.Take(Handle.Id);
	FCustomNavBuildCompletion Completion;
	Completion.Handle = Handle;
	Completion.Key = Record.Key;
	Completion.Status = Record.Status;
	Completion.Revision = Record.Revision;
	Completion.Diagnostics = MoveTemp(Record.Diagnostics);
	Completion.bIsCurrent = IsCurrent(Record.Key, Record.RegionInstanceId, Record.Revision);
	return Completion;
}
