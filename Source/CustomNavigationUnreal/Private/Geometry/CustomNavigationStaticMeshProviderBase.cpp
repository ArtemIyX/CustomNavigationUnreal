// Created by Stalker7274

#include "Geometry/CustomNavigationStaticMeshProviderBase.h"
#include "Geometry/CustomNavigationObjectIds.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"

FCustomNavStaticMeshProviderBase::FCustomNavStaticMeshProviderBase(const FName InDomain)
	: Domain(InDomain)
{
}

bool FCustomNavStaticMeshProviderBase::IsSupportedComponent(const UStaticMeshComponent* Component)
{
	return IsValid(Component) && !Component->IsA<UInstancedStaticMeshComponent>()
		&& !Component->IsA<USplineMeshComponent>();
}

bool FCustomNavStaticMeshProviderBase::RegisterComponent(UStaticMeshComponent* Component)
{
	check(IsInGameThread());
	if (!IsSupportedComponent(Component) || IsRegistered(Component))
	{
		return false;
	}
	FEntry& Entry = Entries.AddDefaulted_GetRef();
	Entry.Component = Component;
	Entry.ObjectKey = FObjectKey(Component);
	Entry.ObjectId = FCustomNavObjectIds::Compute(*Component);
	EntryIndexByKey.Add(Entry.ObjectKey, Entries.Num() - 1);
	return true;
}

int32 FCustomNavStaticMeshProviderBase::RegisterActor(const AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return 0;
	}
	TArray<UStaticMeshComponent*> Components;
	Actor->GetComponents<UStaticMeshComponent>(Components);
	int32 Added = 0;
	for (UStaticMeshComponent* Component : Components)
	{
		Added += RegisterComponent(Component) ? 1 : 0;
	}
	return Added;
}

bool FCustomNavStaticMeshProviderBase::UnregisterComponent(const UStaticMeshComponent* Component)
{
	check(IsInGameThread());
	const int32 Index = FindEntry(Component);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	RemoveEntryAt(Index);
	return true;
}

int32 FCustomNavStaticMeshProviderBase::UnregisterActor(const AActor* Actor)
{
	check(IsInGameThread());
	// Without this, nullptr would match every component that has no owning actor.
	if (!Actor)
	{
		return 0;
	}
	int32 Removed = 0;
	for (int32 Index = Entries.Num() - 1; Index >= 0; --Index)
	{
		const UStaticMeshComponent* Component = Entries[Index].Component.Get();
		if (Component && Component->GetOwner() == Actor)
		{
			RemoveEntryAt(Index);
			++Removed;
		}
	}
	return Removed;
}

void FCustomNavStaticMeshProviderBase::Clear()
{
	check(IsInGameThread());
	for (int32 Index = Entries.Num() - 1; Index >= 0; --Index)
	{
		RemoveEntryAt(Index);
	}
}

bool FCustomNavStaticMeshProviderBase::IsRegistered(const UStaticMeshComponent* Component) const
{
	return FindEntry(Component) != INDEX_NONE;
}

void FCustomNavStaticMeshProviderBase::GetRegisteredComponents(TArray<UStaticMeshComponent*>& OutComponents) const
{
	OutComponents.Reset(Entries.Num());
	for (const FEntry& Entry : Entries)
	{
		if (UStaticMeshComponent* Component = Entry.Component.Get())
		{
			OutComponents.Add(Component);
		}
	}
}

void FCustomNavStaticMeshProviderBase::DrainObservedChanges(TArray<FBox>& OutDirtyBounds)
{
	check(IsInGameThread());
	QueuedBounds.MoveTo(OutDirtyBounds);
}

int32 FCustomNavStaticMeshProviderBase::GatherChanges(TArray<FBox>& OutDirtyBounds)
{
	check(IsInGameThread());
	const int32 NumBefore = OutDirtyBounds.Num();
	for (int32 Index = Entries.Num() - 1; Index >= 0; --Index)
	{
		FEntry& Entry = Entries[Index];
		if (!Entry.Component.IsValid())
		{
			RemoveEntryAt(Index);
			continue;
		}
		FMeshState State;
		const uint64 CurrentRevision = ReadMeshState(Entry, State) ? State.Revision : 0;
		ReportState(Entry, State, CurrentRevision, OutDirtyBounds);
	}

	// Unregistered components, destroyed ones removed above, and changes first seen by CollectGeometry.
	DrainObservedChanges(OutDirtyBounds);
	return OutDirtyBounds.Num() - NumBefore;
}

void FCustomNavStaticMeshProviderBase::ApplyWorldOriginShift(const FVector& Offset)
{
	check(IsInGameThread());
	QueuedBounds.ShiftBy(Offset);
	// Components have already moved and the subsystem rebuilds every region after a shift, so the current state
	// becomes the reported one instead of being reported as a change of every component.
	for (FEntry& Entry : Entries)
	{
		FMeshState State;
		const bool bIsUsable = ReadMeshState(Entry, State);
		Entry.ReportedRevision = bIsUsable ? State.Revision : 0;
		Entry.ReportedBounds = bIsUsable ? State.Bounds : FBox(ForceInit);
	}
}

FString FCustomNavStaticMeshProviderBase::GetDebugName() const
{
	return FString::Printf(TEXT("StaticMeshes(%s, %d)"), *Domain.ToString(), Entries.Num());
}

void FCustomNavStaticMeshProviderBase::ReportState(
	FEntry& Entry, const FMeshState& State, const uint64 CurrentRevision, TArray<FBox>& OutDirtyBounds)
{
	if (CurrentRevision == Entry.ReportedRevision)
	{
		return;
	}
	if (Entry.ReportedRevision != 0)
	{
		OutDirtyBounds.Add(Entry.ReportedBounds);
	}
	if (CurrentRevision != 0)
	{
		OutDirtyBounds.Add(State.Bounds);
	}
	Entry.ReportedRevision = CurrentRevision;
	Entry.ReportedBounds = CurrentRevision != 0 ? State.Bounds : FBox(ForceInit);
}

int32 FCustomNavStaticMeshProviderBase::FindEntry(const UStaticMeshComponent* Component) const
{
	if (!Component)
	{
		return INDEX_NONE;
	}
	const int32* Index = EntryIndexByKey.Find(FObjectKey(Component));
	return Index ? *Index : INDEX_NONE;
}

void FCustomNavStaticMeshProviderBase::RemoveEntryAt(const int32 Index)
{
	check(Entries.IsValidIndex(Index));
	if (Entries[Index].ReportedRevision != 0)
	{
		QueuedBounds.Add(Entries[Index].ReportedBounds);
	}
	EntryIndexByKey.Remove(Entries[Index].ObjectKey);
	Entries.RemoveAtSwap(Index);
	if (Index < Entries.Num())
	{
		EntryIndexByKey.Add(Entries[Index].ObjectKey, Index);
	}
	// Triangles of meshes nobody uses any more would otherwise stay in memory for the provider's lifetime.
	if (Entries.IsEmpty())
	{
		TrianglesByMesh.Reset();
		VertexRemap.Reset();
	}
}
