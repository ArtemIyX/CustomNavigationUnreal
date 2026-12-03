// Created by Stalker7274

#include "Navigation/CustomNavigationBoxGeometryProvider.h"
#include "Navigation/CustomNavigationBoxGeometry.h"
#include "Components/BoxComponent.h"
#include "GameFramework/Actor.h"
#include "UObject/UObjectArray.h"

FCustomNavBoxGeometryProvider::FCustomNavBoxGeometryProvider(const FName InDomain)
	: Domain(InDomain)
{
}

bool FCustomNavBoxGeometryProvider::RegisterBox(UBoxComponent* Box)
{
	check(IsInGameThread());
	if (!IsValid(Box) || IsRegistered(Box))
	{
		return false;
	}
	FEntry& Entry = Entries.AddDefaulted_GetRef();
	Entry.Box = Box;
	Entry.ObjectKey = FObjectKey(Box);
	Entry.ObjectId = ComputeObjectId(*Box);
	EntryIndexByKey.Add(Entry.ObjectKey, Entries.Num() - 1);
	return true;
}

int32 FCustomNavBoxGeometryProvider::RegisterActor(const AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return 0;
	}
	TArray<UBoxComponent*> Boxes;
	Actor->GetComponents<UBoxComponent>(Boxes);
	int32 Added = 0;
	for (UBoxComponent* Box : Boxes)
	{
		Added += RegisterBox(Box) ? 1 : 0;
	}
	return Added;
}

bool FCustomNavBoxGeometryProvider::UnregisterBox(const UBoxComponent* Box)
{
	check(IsInGameThread());
	const int32 Index = FindEntry(Box);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	RemoveEntryAt(Index);
	return true;
}

int32 FCustomNavBoxGeometryProvider::UnregisterActor(const AActor* Actor)
{
	check(IsInGameThread());
	// Without this, nullptr would match every box that has no owning actor.
	if (!Actor)
	{
		return 0;
	}
	int32 Removed = 0;
	for (int32 Index = Entries.Num() - 1; Index >= 0; --Index)
	{
		const UBoxComponent* Box = Entries[Index].Box.Get();
		if (Box && Box->GetOwner() == Actor)
		{
			RemoveEntryAt(Index);
			++Removed;
		}
	}
	return Removed;
}

void FCustomNavBoxGeometryProvider::Clear()
{
	check(IsInGameThread());
	for (int32 Index = Entries.Num() - 1; Index >= 0; --Index)
	{
		RemoveEntryAt(Index);
	}
}

bool FCustomNavBoxGeometryProvider::IsRegistered(const UBoxComponent* Box) const
{
	return FindEntry(Box) != INDEX_NONE;
}

void FCustomNavBoxGeometryProvider::GetRegisteredBoxes(TArray<UBoxComponent*>& OutBoxes) const
{
	OutBoxes.Reset(Entries.Num());
	for (const FEntry& Entry : Entries)
	{
		if (UBoxComponent* Box = Entry.Box.Get())
		{
			OutBoxes.Add(Box);
		}
	}
}

int32 FCustomNavBoxGeometryProvider::GatherChanges(TArray<FBox>& OutDirtyBounds)
{
	check(IsInGameThread());
	const int32 NumBefore = OutDirtyBounds.Num();
	for (int32 Index = Entries.Num() - 1; Index >= 0; --Index)
	{
		FEntry& Entry = Entries[Index];
		if (!Entry.Box.IsValid())
		{
			RemoveEntryAt(Index);
			continue;
		}
		FBoxState State;
		const uint64 CurrentRevision = ReadBoxState(Entry.Box.Get(), State) ? State.Revision : 0;
		ReportState(Entry, State, CurrentRevision, OutDirtyBounds);
	}

	// Unregistered boxes, destroyed ones removed above, and changes first seen by CollectGeometry.
	OutDirtyBounds.Append(QueuedBounds);
	QueuedBounds.Reset();
	return OutDirtyBounds.Num() - NumBefore;
}

ECustomNavCollectStatus FCustomNavBoxGeometryProvider::CollectGeometry(const FCustomNavGeometryRequest& Request,
	FCustomNavGeometryCollector& Collector, FCustomNavDiagnostics& Diagnostics)
{
	check(IsInGameThread());
	TArray<FBox> NewDirtyBounds;
	for (FEntry& Entry : Entries)
	{
		FBoxState State;
		const bool bIsUsable = ReadBoxState(Entry.Box.Get(), State);
		// The build captures this state, so the next GatherChanges must compare against it, not the last poll.
		ReportState(Entry, State, bIsUsable ? State.Revision : 0, NewDirtyBounds);
		QueueAllDirtyBounds(NewDirtyBounds);
		if (!bIsUsable)
		{
			continue;
		}
		if (Request.WorldBounds.IsValid && !State.Bounds.Intersect(Request.WorldBounds))
		{
			continue;
		}
		// AddOrientedBox records its own diagnostic on failure; a box that cannot be added fails the whole collection.
		const FCustomNavSourceKey Key(Domain, Entry.ObjectId);
		if (!Collector.AddOrientedBox(Key, State.Revision, State.BoxToWorld, State.Extent, Filter.Area))
		{
			return ECustomNavCollectStatus::Failed;
		}
	}
	return ECustomNavCollectStatus::Success;
}

void FCustomNavBoxGeometryProvider::ApplyWorldOriginShift(const FVector& Offset)
{
	check(IsInGameThread());
	for (FBox& Bounds : QueuedBounds)
	{
		Bounds = Bounds.ShiftBy(Offset);
	}
	// Components have already moved, so every revision changed. The subsystem rebuilds every region after a shift, so
	// the current state becomes the reported one instead of being reported as a change of every box.
	for (FEntry& Entry : Entries)
	{
		FBoxState State;
		const bool bIsUsable = ReadBoxState(Entry.Box.Get(), State);
		Entry.ReportedRevision = bIsUsable ? State.Revision : 0;
		Entry.ReportedBounds = bIsUsable ? State.Bounds : FBox(ForceInit);
	}
}

FString FCustomNavBoxGeometryProvider::GetDebugName() const
{
	return FString::Printf(TEXT("Boxes(%s, %d)"), *Domain.ToString(), Entries.Num());
}

bool FCustomNavBoxGeometryProvider::ReadBoxState(const UBoxComponent* Box, FBoxState& OutState) const
{
	if (!IsValid(Box) || !Box->IsRegistered() || Box->IsBeingDestroyed() || !PassesFilter(*Box))
	{
		return false;
	}
	OutState.BoxToWorld = Box->GetComponentTransform();
	// BoxExtent is not clamped; a negative component would mirror the corners without flipping the winding.
	OutState.Extent = Box->GetUnscaledBoxExtent().GetAbs();
	OutState.Bounds = FCustomNavBoxGeometry::ComputeBounds(OutState.BoxToWorld, OutState.Extent);
	OutState.Revision = ComputeRevision(OutState.BoxToWorld, OutState.Extent);
	return true;
}

bool FCustomNavBoxGeometryProvider::PassesFilter(const UBoxComponent& Box) const
{
	if (Filter.bSkipWithoutCollision && Box.GetCollisionEnabled() == ECollisionEnabled::NoCollision)
	{
		return false;
	}
	if (Filter.bSkipHiddenInGame && Box.bHiddenInGame)
	{
		return false;
	}
	return true;
}

uint64 FCustomNavBoxGeometryProvider::ComputeRevision(const FTransform& BoxToWorld, const FVector& Extent) const
{
	const FVector Location = BoxToWorld.GetLocation();
	const FQuat Rotation = BoxToWorld.GetRotation();
	const FVector Scale = BoxToWorld.GetScale3D();
	const double Values[] = {
		Location.X,
		Location.Y,
		Location.Z,
		Rotation.X,
		Rotation.Y,
		Rotation.Z,
		Rotation.W,
		Scale.X,
		Scale.Y,
		Scale.Z,
		Extent.X,
		Extent.Y,
		Extent.Z,
		static_cast<double>(Filter.Area),
	};
	const uint64 Hash = CityHash64(reinterpret_cast<const char*>(Values), sizeof(Values));
	// 0 means "not usable" in FEntry::ReportedRevision.
	return Hash != 0 ? Hash : 1;
}

void FCustomNavBoxGeometryProvider::ReportState(
	FEntry& Entry, const FBoxState& State, const uint64 CurrentRevision, TArray<FBox>& OutDirtyBounds)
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

int32 FCustomNavBoxGeometryProvider::FindEntry(const UBoxComponent* Box) const
{
	if (!Box)
	{
		return INDEX_NONE;
	}
	const int32* Index = EntryIndexByKey.Find(FObjectKey(Box));
	return Index ? *Index : INDEX_NONE;
}

void FCustomNavBoxGeometryProvider::RemoveEntryAt(const int32 Index)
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

void FCustomNavBoxGeometryProvider::QueueAllDirtyBounds(TArray<FBox>& InOutBounds)
{
	for (const FBox& Bounds : InOutBounds)
	{
		QueueDirtyBounds(Bounds);
	}
	InOutBounds.Reset();
}

void FCustomNavBoxGeometryProvider::QueueDirtyBounds(const FBox& Bounds)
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

uint64 FCustomNavBoxGeometryProvider::ComputeObjectId(const UBoxComponent& Box)
{
	// Object index plus serial number: unique for the whole process run, unchanged by a rename, and the same for every
	// provider that sees this component, so providers sharing a domain deduplicate it.
	const int32 ObjectIndex = GUObjectArray.ObjectToIndex(&Box);
	const int32 SerialNumber = GUObjectArray.AllocateSerialNumber(ObjectIndex);
	return (static_cast<uint64>(static_cast<uint32>(SerialNumber)) << ObjectIdSerialShift)
		| static_cast<uint32>(ObjectIndex);
}
