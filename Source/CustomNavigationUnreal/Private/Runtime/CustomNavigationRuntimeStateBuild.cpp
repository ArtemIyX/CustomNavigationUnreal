// Created by Stalker7274

#include "Data/Struct/CustomNavigationBuildCompletion.h"
#include "Data/Struct/CustomNavigationBuildTurn.h"
#include "Query/CustomNavigationDetourMesh.h"
#include "Data/Struct/CustomNavigationTileCompletion.h"
#include "Runtime/CustomNavigationRuntimeProbe.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "Misc/ScopeLock.h"
#include <type_traits>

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
	OutTurn.Mode = Region.Mode;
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
	OutTurn.GeometryRegistry = Region.GeometryRegistry;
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
	const FCustomNavTileContributionMapPtr TurnContributions = Turn.GeometryRegistry.Reset();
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
#if WITH_DEV_AUTOMATION_TESTS
	if (Outcome.Mesh.IsValid() && ProbeForTesting.IsValid())
	{
		ProbeForTesting->OnBuildReadyToPublish();
	}
#endif
	FCustomNavReleasedData Released;
	const FScopeLock ScopeLock(&Lock);
	FCustomNavRuntimeRegion* const Region = FindTurnRegion(Turn);
	if (Region == nullptr)
	{
		return false;
	}
	ResolveBuild(*Region, Outcome.Status, Outcome.Diagnostics, Released);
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
	CollectRecords(InOutHandles, OutCompletions);
}

void FCustomNavRuntimeState::CollectTiles(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<FCustomNavTileCompletion>& OutCompletions)
{
	CollectRecords(InOutHandles, OutCompletions);
}

template <typename TCompletion>
void FCustomNavRuntimeState::CollectRecords(
	TArray<FCustomNavRequestHandle>& InOutHandles, TArray<TCompletion>& OutCompletions)
{
	int32 NumPending = 0;
	TArray<TCompletion> Block;
	Block.Reserve(FMath::Min(CollectBlockSize, InOutHandles.Num()));
	TSet<FRequestId> CollectedIds;
	for (int32 First = 0; First < InOutHandles.Num();)
	{
		const int32 End = First + FMath::Min(CollectBlockSize, InOutHandles.Num() - First);
		CollectRecordBlock(InOutHandles, First, End, NumPending, Block);
#if WITH_DEV_AUTOMATION_TESTS
		if (ProbeForTesting.IsValid())
		{
			ProbeForTesting->OnCollectionBlockFinished();
		}
#endif
		for (TCompletion& Completion : Block)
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

template <typename TCompletion>
void FCustomNavRuntimeState::CollectRecordBlock(TArray<FCustomNavRequestHandle>& InOutHandles, const int32 First,
	const int32 End, int32& InOutNumPending, TArray<TCompletion>& OutCompletions)
{
	constexpr bool bIsTileCollection = std::is_same_v<TCompletion, FCustomNavTileCompletion>;
	const FScopeLock ScopeLock(&Lock);
	for (int32 Index = First; Index < End; ++Index)
	{
		const FCustomNavRequestHandle Handle = InOutHandles[Index];
		const FCustomNavBuildRecord* const Record = Builds.Find(Handle.Id);
		// A record of the other kind is unknown here and stays for its own collector.
		if (Record == nullptr || (Record->bIsTile != 0) != bIsTileCollection)
		{
			continue;
		}
		if (Record->bIsFinished)
		{
			TakeRecord(Handle, OutCompletions);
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

void FCustomNavRuntimeState::TakeRecord(
	const FCustomNavRequestHandle& Handle, TArray<FCustomNavBuildCompletion>& OutCompletions)
{
	FCustomNavBuildRecord Record = Builds.Take(Handle.Id);
	FCustomNavBuildCompletion& Completion = OutCompletions.AddDefaulted_GetRef();
	Completion.Handle = Handle;
	Completion.Key = Record.Key;
	Completion.Status = Record.Status;
	Completion.Revision = Record.Revision;
	Completion.Diagnostics = MoveTemp(Record.Diagnostics);
	Completion.bIsCurrent = IsCurrent(Record.Key, Record.RegionInstanceId, Record.Revision);
}

void FCustomNavRuntimeState::TakeRecord(
	const FCustomNavRequestHandle& Handle, TArray<FCustomNavTileCompletion>& OutCompletions)
{
	FCustomNavBuildRecord Record = Builds.Take(Handle.Id);
	FCustomNavTileCompletion& Completion = OutCompletions.AddDefaulted_GetRef();
	Completion.Handle = Handle;
	Completion.Key = Record.Tile;
	Completion.Generation = Record.Generation;
	Completion.InputRevision = Record.InputRevision;
	Completion.Revision = Record.Revision;
	Completion.Status = Record.Status;
	Completion.Diagnostics = MoveTemp(Record.Diagnostics);
}
