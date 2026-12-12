// Created by Stalker7274

#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Build/CustomNavigationTiledRegion.h"
#include "Data/Struct/CustomNavigationCancellation.h"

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
