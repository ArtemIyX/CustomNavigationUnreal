// Created by Stalker7274

#include "Navigation/CustomNavigationBoxGeometryProvider.h"
#include "Navigation/CustomNavigationBoxGeometry.h"
#include "Components/BoxComponent.h"
#include "GameFramework/Actor.h"

FCustomNavBoxGeometryProvider::FCustomNavBoxGeometryProvider(const FName InDomain)
	: Domain(InDomain)
{
}

bool FCustomNavBoxGeometryProvider::RegisterBox(UBoxComponent* Box)
{
	if (!IsValid(Box) || IsRegistered(Box))
	{
		return false;
	}
	FEntry& Entry = Entries.AddDefaulted_GetRef();
	Entry.Box = Box;
	Entry.ObjectId = ComputeObjectId(*Box);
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
		if (CurrentRevision == Entry.ReportedRevision)
		{
			continue;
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
		Entry.ReportedBounds = State.Bounds;
	}

	// Unregistered boxes, and destroyed ones removed above.
	OutDirtyBounds.Append(RemovedBounds);
	RemovedBounds.Reset();
	return OutDirtyBounds.Num() - NumBefore;
}

ECustomNavCollectStatus FCustomNavBoxGeometryProvider::CollectGeometry(const FCustomNavGeometryRequest& Request,
	FCustomNavGeometryCollector& Collector, FCustomNavDiagnostics& Diagnostics)
{
	for (const FEntry& Entry : Entries)
	{
		FBoxState State;
		if (!ReadBoxState(Entry.Box.Get(), State))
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
	OutState.Extent = Box->GetUnscaledBoxExtent();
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

int32 FCustomNavBoxGeometryProvider::FindEntry(const UBoxComponent* Box) const
{
	if (!Box)
	{
		return INDEX_NONE;
	}
	for (int32 Index = 0; Index < Entries.Num(); ++Index)
	{
		if (Entries[Index].Box.Get() == Box)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

void FCustomNavBoxGeometryProvider::RemoveEntryAt(const int32 Index)
{
	if (Entries[Index].ReportedRevision != 0)
	{
		RemovedBounds.Add(Entries[Index].ReportedBounds);
	}
	Entries.RemoveAt(Index);
}

uint64 FCustomNavBoxGeometryProvider::ComputeObjectId(const UBoxComponent& Box)
{
	// The path is stable across sessions, so two providers that see the same box produce the same key.
	const FString Path = Box.GetPathName();
	return CityHash64(reinterpret_cast<const char*>(*Path), Path.Len() * sizeof(TCHAR));
}
