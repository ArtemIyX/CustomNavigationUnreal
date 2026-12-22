// Created by Stalker7274

#include "Runtime/CustomNavigationRuntimeState.h"
#include "Data/Struct/CustomNavigationRuntimeConfig.h"
#include "Misc/ScopeLock.h"

std::atomic<FCustomNavRuntimeState::FRequestId> FCustomNavRuntimeState::LastRequestId{
	FCustomNavRequestHandle::InvalidId};

FCustomNavRuntimeState::FCustomNavRuntimeState(const FCustomNavRuntimeConfig& Config)
	: Builds(Config.MaxBuildRequests)
	, Queries(Config)
	, GeometryBudget(MakeShared<FCustomNavMemoryBudget, ESPMode::ThreadSafe>(Config.MaxGeometryBytes))
	, RetainedMeshes(Config.MaxRetainedMeshBytes)
	, MaxRegions(Config.MaxRegions)
	, MaxResidentTiles(Config.MaxResidentTiles)
#if WITH_DEV_AUTOMATION_TESTS
	, ProbeForTesting(Config.ProbeForTesting)
#endif
{
}

bool FCustomNavRuntimeState::RemoveRegion(const FCustomNavRegionKey& Key)
{
	FCustomNavReleasedData Released;
	const FScopeLock ScopeLock(&Lock);
	if (!Regions.Contains(Key))
	{
		return false;
	}
	DetachRegion(Key, ECustomNavBuildStatus::Cancelled, Released);
	return true;
}

bool FCustomNavRuntimeState::Cancel(const FCustomNavRequestHandle& Handle)
{
	FCustomNavReleasedData Released;
	const FScopeLock ScopeLock(&Lock);
	if (Queries.Cancel(Handle.Id))
	{
		return true;
	}
	const FCustomNavBuildRecord* const Record = Builds.Find(Handle.Id);
	if (Record == nullptr || Record->bIsFinished)
	{
		return false;
	}
	if (Record->bIsGeometry)
	{
		CancelGeometry(*Record, Handle.Id);
		return true;
	}
	if (Record->bIsTile)
	{
		CancelTile(*Record, Handle.Id, Released);
		return true;
	}
	FCustomNavRuntimeRegion* const Region = FindInstance(Record->Key, Record->RegionInstanceId);
	check(Region != nullptr && Region->BuildId == Handle.Id);
	CancelBuild(*Region, Released);
	return true;
}

FCustomNavRegionMeshPtr FCustomNavRuntimeState::GetCurrentMesh(const FCustomNavRegionKey& Key) const
{
	const FScopeLock ScopeLock(&Lock);
	const FCustomNavRuntimeRegion* const Region = Regions.Find(Key);
	return Region != nullptr ? Region->Outcome.Mesh : nullptr;
}

FCustomNavRuntimeStats FCustomNavRuntimeState::GetStats() const
{
	const FScopeLock ScopeLock(&Lock);
	FCustomNavRuntimeStats Stats;
	Stats.NumPathRequests = Queries.Num();
	Stats.PathResultBytes = Queries.GetReservedBytes();
#if WITH_DEV_AUTOMATION_TESTS
	Stats.NumQueuedPathIdsForTesting = Queries.NumQueuedIdsForTesting();
#endif
	Stats.NumBuildRequests = Builds.Num();
	Stats.GeometryBytes = GeometryBudget->GetReserved();
	Stats.NumRegions = Regions.Num();
	Stats.NumResidentTiles = NumResidentTiles;
	for (const TPair<FCustomNavRegionKey, FCustomNavRuntimeRegion>& Pair : Regions)
	{
		Stats.TileCacheBytes += Pair.Value.TileCacheBytes;
	}
	Stats.RetainedMeshBytes = RetainedMeshes.CountBytes();
	return Stats;
}

void FCustomNavRuntimeState::Close()
{
	FCustomNavReleasedData Released;
	const FScopeLock ScopeLock(&Lock);
	if (IsClosed())
	{
		return;
	}
	bIsClosed.store(true, std::memory_order_relaxed);
	TArray<FCustomNavRegionKey> Keys;
	Regions.GenerateKeyArray(Keys);
	for (const FCustomNavRegionKey& Key : Keys)
	{
		DetachRegion(Key, ECustomNavBuildStatus::Cancelled, Released);
	}
	Queries.CancelAll();
}

FCustomNavRuntimeState::FRequestId FCustomNavRuntimeState::MakeRequestId()
{
	return LastRequestId.fetch_add(1, std::memory_order_relaxed) + 1;
}

FCustomNavRuntimeRegion* FCustomNavRuntimeState::FindInstance(
	const FCustomNavRegionKey& Key, const FInstanceId InstanceId)
{
	FCustomNavRuntimeRegion* const Region = Regions.Find(Key);
	return Region != nullptr && Region->InstanceId == InstanceId ? Region : nullptr;
}

bool FCustomNavRuntimeState::IsCurrent(
	const FCustomNavRegionKey& Key, const FInstanceId InstanceId, const FRevision Revision) const
{
	const FCustomNavRuntimeRegion* const Region = Regions.Find(Key);
	return Region != nullptr && Region->InstanceId == InstanceId && Region->Revision == Revision;
}

void FCustomNavRuntimeState::ResolveBuild(FCustomNavRuntimeRegion& Region, const ECustomNavBuildStatus Status,
	const FCustomNavDiagnostics& Diagnostics, FCustomNavReleasedData& Released)
{
	if (Region.BuildId == FCustomNavRequestHandle::InvalidId)
	{
		return;
	}
	if (Region.Mode == ECustomNavRegionMode::Streaming)
	{
		ResolveTileWaiters(Region, Status, Diagnostics, Released);
	}
	else
	{
		Builds.Finish(Region.BuildId, Status, Diagnostics);
	}
	Region.BuildId = FCustomNavRequestHandle::InvalidId;
}

void FCustomNavRuntimeState::CancelPreparation(const FCustomNavRuntimeRegion& Region)
{
	if (Region.PreparationCancellation.IsValid())
	{
		Region.PreparationCancellation->Cancel();
	}
}

void FCustomNavRuntimeState::CancelBake(const FCustomNavRuntimeRegion& Region)
{
	if (Region.RunningBake.Cancellation.IsValid())
	{
		Region.RunningBake.Cancellation->Cancel();
	}
}

void FCustomNavRuntimeState::CancelBuild(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released)
{
	ResolveBuild(Region, ECustomNavBuildStatus::Cancelled, FCustomNavDiagnostics(), Released);
	CancelPreparation(Region);
	CancelBake(Region);
	if (Region.Residency.Mode == ECustomNavTileResidency::CallerDriven)
	{
		// Cancelled publication may never absorb pending unloads. Retire its cache without touching an active turn.
		Released.Builds.Add(MoveTemp(Region.Build));
		Region.Build = MakeShared<FCustomNavRegionBuild, ESPMode::ThreadSafe>();
		Region.TileCacheBytes = 0;
		Region.Pending = FCustomNavPendingInput();
		Region.Pending.bIsReset = true;
		if (Region.Residency.ResidentTiles.IsValid())
		{
			Region.Pending.LoadedTiles = *Region.Residency.ResidentTiles;
		}
		Region.PreparationCancellation.Reset();
		Region.RunningBake = FCustomNavRunningBake();
	}
	Region.Outcome.Status = ECustomNavBuildStatus::Cancelled;
	Released.Geometry.Add(MoveTemp(Region.Geometry));
	BuildOrder.Remove(Region.Request.Key);
}

void FCustomNavRuntimeState::DetachRegion(
	const FCustomNavRegionKey& Key, const ECustomNavBuildStatus Status, FCustomNavReleasedData& Released)
{
	FCustomNavRuntimeRegion& Region = Regions.FindChecked(Key);
	ResolveBuild(Region, Status, FCustomNavDiagnostics(), Released);
	CancelPreparation(Region);
	CancelBake(Region);
	BuildOrder.Remove(Key);
	RetireMesh(Region, Released);
	ResetResidency(Region, Released);
	Released.Regions.Add(MoveTemp(Region));
	Regions.Remove(Key);
}

void FCustomNavRuntimeState::RetireMesh(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released)
{
	RetainedMeshes.Retire(Region.Outcome.Mesh, Region.MeshBytes);
	Released.Meshes.Add(MoveTemp(Region.Outcome.Mesh));
	Region.MeshBytes = FCustomNavMeshAllocationSizes();
}
