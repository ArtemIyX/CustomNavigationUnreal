// Created by Stalker7274

#include "Navigation/CustomNavigationStaticMeshGeometryProvider.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "UObject/UObjectArray.h"

FCustomNavStaticMeshGeometryProvider::FCustomNavStaticMeshGeometryProvider(const FName InDomain)
	: Domain(InDomain)
{
}

bool FCustomNavStaticMeshGeometryProvider::RegisterComponent(UStaticMeshComponent* Component)
{
	check(IsInGameThread());
	if (!IsValid(Component) || Component->IsA<UInstancedStaticMeshComponent>() || IsRegistered(Component))
	{
		return false;
	}
	FEntry& Entry = Entries.AddDefaulted_GetRef();
	Entry.Component = Component;
	Entry.ObjectKey = FObjectKey(Component);
	Entry.ObjectId = ComputeObjectId(*Component);
	EntryIndexByKey.Add(Entry.ObjectKey, Entries.Num() - 1);
	return true;
}

int32 FCustomNavStaticMeshGeometryProvider::RegisterActor(const AActor* Actor)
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

bool FCustomNavStaticMeshGeometryProvider::UnregisterComponent(const UStaticMeshComponent* Component)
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

int32 FCustomNavStaticMeshGeometryProvider::UnregisterActor(const AActor* Actor)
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

void FCustomNavStaticMeshGeometryProvider::Clear()
{
	check(IsInGameThread());
	for (int32 Index = Entries.Num() - 1; Index >= 0; --Index)
	{
		RemoveEntryAt(Index);
	}
}

bool FCustomNavStaticMeshGeometryProvider::IsRegistered(const UStaticMeshComponent* Component) const
{
	return FindEntry(Component) != INDEX_NONE;
}

void FCustomNavStaticMeshGeometryProvider::GetRegisteredComponents(TArray<UStaticMeshComponent*>& OutComponents) const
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

int32 FCustomNavStaticMeshGeometryProvider::GatherChanges(TArray<FBox>& OutDirtyBounds)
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
		const uint64 CurrentRevision = ReadMeshState(Entry.Component.Get(), State) ? State.Revision : 0;
		ReportState(Entry, State, CurrentRevision, OutDirtyBounds);
	}

	// Unregistered components, destroyed ones removed above, and changes first seen by CollectGeometry.
	OutDirtyBounds.Append(QueuedBounds);
	QueuedBounds.Reset();
	return OutDirtyBounds.Num() - NumBefore;
}

void FCustomNavStaticMeshGeometryProvider::ApplyWorldOriginShift(const FVector& Offset)
{
	check(IsInGameThread());
	for (FBox& Bounds : QueuedBounds)
	{
		Bounds = Bounds.ShiftBy(Offset);
	}
	// Components have already moved and the subsystem rebuilds every region after a shift, so the current state
	// becomes the reported one instead of being reported as a change of every component.
	for (FEntry& Entry : Entries)
	{
		FMeshState State;
		const bool bIsUsable = ReadMeshState(Entry.Component.Get(), State);
		Entry.ReportedRevision = bIsUsable ? State.Revision : 0;
		Entry.ReportedBounds = bIsUsable ? State.Bounds : FBox(ForceInit);
	}
}

FString FCustomNavStaticMeshGeometryProvider::GetDebugName() const
{
	return FString::Printf(TEXT("StaticMeshes(%s, %d)"), *Domain.ToString(), Entries.Num());
}

void FCustomNavStaticMeshGeometryProvider::ReportState(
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

int32 FCustomNavStaticMeshGeometryProvider::FindEntry(const UStaticMeshComponent* Component) const
{
	if (!Component)
	{
		return INDEX_NONE;
	}
	const int32* Index = EntryIndexByKey.Find(FObjectKey(Component));
	return Index ? *Index : INDEX_NONE;
}

void FCustomNavStaticMeshGeometryProvider::RemoveEntryAt(const int32 Index)
{
	check(Entries.IsValidIndex(Index));
	if (Entries[Index].ReportedRevision != 0)
	{
		QueueDirtyBounds(Entries[Index].ReportedBounds);
	}
	EntryIndexByKey.Remove(Entries[Index].ObjectKey);
	Entries.RemoveAtSwap(Index);
	if (Index < Entries.Num())
	{
		EntryIndexByKey.Add(Entries[Index].ObjectKey, Index);
	}
}

void FCustomNavStaticMeshGeometryProvider::QueueAllDirtyBounds(TArray<FBox>& InOutBounds)
{
	for (const FBox& Bounds : InOutBounds)
	{
		QueueDirtyBounds(Bounds);
	}
	InOutBounds.Reset();
}

void FCustomNavStaticMeshGeometryProvider::QueueDirtyBounds(const FBox& Bounds)
{
	if (QueuedBounds.Num() < MaxQueuedBounds)
	{
		QueuedBounds.Add(Bounds);
		return;
	}
	// A larger dirty area is always safe: it only rebuilds more.
	FBox Merged = Bounds;
	for (const FBox& Queued : QueuedBounds)
	{
		Merged += Queued;
	}
	QueuedBounds.Reset();
	QueuedBounds.Add(Merged);
}

uint64 FCustomNavStaticMeshGeometryProvider::ComputeObjectId(const UObject& Object)
{
	// Object index plus serial number: unique for the whole process run, and the same for every provider that sees the
	// object, so providers sharing a domain deduplicate it.
	const int32 ObjectIndex = GUObjectArray.ObjectToIndex(&Object);
	const int32 SerialNumber = GUObjectArray.AllocateSerialNumber(ObjectIndex);
	return (static_cast<uint64>(static_cast<uint32>(SerialNumber)) << ObjectIdSerialShift)
		 | static_cast<uint32>(ObjectIndex);
}
