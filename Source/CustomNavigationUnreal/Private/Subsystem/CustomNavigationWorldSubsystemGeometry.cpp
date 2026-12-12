// Created by Stalker7274

#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Build/CustomNavigationTiledRegion.h"
#include "Data/Struct/CustomNavigationCollectionStamp.h"

namespace CustomNavigationPrivate
{
	static const FName StageCollectName(TEXT("Collect"));
}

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

bool UCustomNavigationWorldSubsystem::CollectGeometry(const FCustomNavGeometryRequest& Request,
	FCustomNavGeometryCollector& Collector, FCustomNavDiagnostics& Diagnostics, bool& bOutDynamicUnsupported,
	TArray<FBox>* OutObservedChanges)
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
	if (OutObservedChanges)
	{
		for (const FProviderEntry& Entry : Ordered)
		{
			if (Entry.Provider->ReportsGeometryChanges())
			{
				Entry.Provider->DrainObservedChanges(*OutObservedChanges);
			}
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
	const FCustomNavCollectionStamp& Stamp, FCustomNavDiagnostics& Diagnostics, const bool bAllowNewerRevision)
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
	if (!bAllowNewerRevision && Record->DesiredRevision != Stamp.DesiredRevision)
	{
		// Something changed while collecting; the region is already queued again.
		return nullptr;
	}
	return Record;
}
