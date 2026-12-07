// Created by Stalker7274

#include "Navigation/Debug/CustomNavigationDebugActor.h"
#include "Navigation/CustomNavigationBoxGeometryProvider.h"
#include "Navigation/CustomNavigationStaticMeshGeometryProvider.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Components/BoxComponent.h"

void ACustomNavigationDebugActor::RegisterBoxActor(AActor* Actor)
{
	if (!IsValid(Actor) || Actor == this || Actor->GetWorld() != GetWorld())
	{
		return;
	}
	if (BoxSourceActors.Contains(Actor))
	{
		return;
	}
	// BoxSourceActors is saved: record the change for undo and mark the level dirty in the editor.
	Modify();
	BoxSourceActors.Add(Actor);
	BuildNavigation();
}

void ACustomNavigationDebugActor::UnregisterBoxActor(AActor* Actor)
{
	if (!BoxSourceActors.Contains(Actor))
	{
		return;
	}
	Modify();
	BoxSourceActors.Remove(Actor);
	BuildNavigation();
}

void ACustomNavigationDebugActor::RegisterBoxComponent(UBoxComponent* Box)
{
	if (!IsValid(Box) || Box == BuildVolume || Box->GetWorld() != GetWorld())
	{
		return;
	}
	if (RuntimeBoxes.Contains(Box))
	{
		return;
	}
	RuntimeBoxes.Add(Box);
	BuildNavigation();
}

void ACustomNavigationDebugActor::UnregisterBoxComponent(UBoxComponent* Box)
{
	if (RuntimeBoxes.Remove(Box) == 0)
	{
		return;
	}
	BuildNavigation();
}

void ACustomNavigationDebugActor::RefreshBoxSources(UCustomNavigationWorldSubsystem& Subsystem)
{
	CompactRuntimeBoxes();
	TSet<UBoxComponent*> WantedBoxes;
	CollectWantedBoxes(WantedBoxes);
	if (WantedBoxes.Num() == 0)
	{
		// An empty provider that does not report changes would warn on every build; unregistering invalidates the
		// regions its boxes were in, and the provider is created again when boxes come back.
		ReleaseBoxProvider(&Subsystem);
		return;
	}
	if (!BoxProvider.IsValid())
	{
		// A unique domain per actor, like the test scene, so two debug actors never report conflicting keys.
		BoxProvider =
			MakeShared<FCustomNavBoxGeometryProvider>(FName(*FString::Printf(TEXT("DebugBoxes_%s"), *GetPathName())));
	}
	BoxProvider->SetFilter(BoxFilter);
	BoxProvider->SetReportsGeometryChanges(bAutoDetectBoxChanges);
	SyncBoxRegistrations(WantedBoxes);

	if (!BoxProviderHandle.IsValid())
	{
		BoxProviderHandle = Subsystem.RegisterGeometryProvider(BoxProvider.ToSharedRef()); // invalidates all regions
		// Registration already invalidated everything; only the provider's reported state has to catch up.
		TArray<FBox> AlreadyInvalidated;
		const int32 NumAlreadyInvalidated = BoxProvider->GatherChanges(AlreadyInvalidated);
		UE_LOG(LogCustomNavigation, Verbose, TEXT("%s: box provider registered with %d boxes (%d bounds)"), *GetName(),
			BoxProvider->NumBoxes(), NumAlreadyInvalidated);
		return;
	}
	InvalidateChangedBoxes(Subsystem);
}

void ACustomNavigationDebugActor::CompactRuntimeBoxes()
{
	for (int32 Index = RuntimeBoxes.Num() - 1; Index >= 0; --Index)
	{
		if (!RuntimeBoxes[Index].IsValid())
		{
			RuntimeBoxes.RemoveAtSwap(Index);
		}
	}
}

void ACustomNavigationDebugActor::CollectWantedBoxes(TSet<UBoxComponent*>& OutBoxes) const
{
	OutBoxes.Reset();
	const UWorld* World = GetWorld();
	TArray<UBoxComponent*> ActorBoxes;
	for (const AActor* Actor : BoxSourceActors)
	{
		// Another world's boxes would add obstacles at their coordinates to this world's mesh (several PIE worlds).
		if (!IsValid(Actor) || Actor == this || Actor->GetWorld() != World)
		{
			continue;
		}
		Actor->GetComponents<UBoxComponent>(ActorBoxes);
		OutBoxes.Append(ActorBoxes);
	}
	for (const TWeakObjectPtr<UBoxComponent>& Box : RuntimeBoxes)
	{
		if (Box.IsValid() && Box->GetWorld() == World)
		{
			OutBoxes.Add(Box.Get());
		}
	}
	OutBoxes.Remove(BuildVolume.Get());
}

void ACustomNavigationDebugActor::SyncBoxRegistrations(const TSet<UBoxComponent*>& WantedBoxes)
{
	TArray<UBoxComponent*> RegisteredBoxes;
	BoxProvider->GetRegisteredBoxes(RegisteredBoxes);
	for (const UBoxComponent* Box : RegisteredBoxes)
	{
		if (!WantedBoxes.Contains(Box))
		{
			// Box comes from the provider's own list, so it is always registered.
			ensure(BoxProvider->UnregisterBox(Box));
		}
	}
	for (UBoxComponent* Box : WantedBoxes)
	{
		if (!BoxProvider->IsRegistered(Box) && !BoxProvider->RegisterBox(Box))
		{
			// Only a component that is being destroyed gets here; the next refresh drops it from the wanted set.
			UE_LOG(LogCustomNavigation, Verbose, TEXT("%s: box %s was not registered"), *GetName(), *GetNameSafe(Box));
		}
	}
}

void ACustomNavigationDebugActor::InvalidateChangedBoxes(UCustomNavigationWorldSubsystem& Subsystem)
{
	TArray<FBox> DirtyBounds;
	if (BoxProvider->GatherChanges(DirtyBounds) == 0)
	{
		return;
	}
	// Provider contract: report the old and the new area of every change.
	for (const FBox& Bounds : DirtyBounds)
	{
		Subsystem.InvalidateGeometry(Bounds);
	}
}

void ACustomNavigationDebugActor::ReleaseBoxProvider(UCustomNavigationWorldSubsystem* Subsystem)
{
	if (Subsystem && BoxProviderHandle.IsValid())
	{
		Subsystem->UnregisterGeometryProvider(BoxProviderHandle);
	}
	BoxProviderHandle.Reset();
	BoxProvider.Reset();
}

void ACustomNavigationDebugActor::SetAutoDetectBoxChanges(const bool bInAutoDetect)
{
	bAutoDetectBoxChanges = bInAutoDetect;
	if (BoxProvider.IsValid())
	{
		BoxProvider->SetReportsGeometryChanges(bAutoDetectBoxChanges);
	}
	if (MeshProvider.IsValid())
	{
		MeshProvider->SetReportsGeometryChanges(bAutoDetectBoxChanges);
	}
	UpdateTickInterval();
}

void ACustomNavigationDebugActor::SetBoxPollInterval(const float InInterval)
{
	BoxPollInterval = FMath::Max(0.f, InInterval);
	UpdateTickInterval();
}

void ACustomNavigationDebugActor::UpdateTickInterval()
{
	SetActorTickInterval(BoxPollInterval);
	// The actor ticks only to poll the boxes and meshes.
	SetActorTickEnabled(bAutoDetectBoxChanges);
}

void ACustomNavigationDebugActor::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bAutoDetectBoxChanges)
	{
		return;
	}
	UCustomNavigationWorldSubsystem* Subsystem = BoundSubsystem.Get();
	if (!Subsystem || Subsystem->IsClosing())
	{
		return;
	}
	RefreshBoxSources(*Subsystem);
	RefreshMeshSources(*Subsystem);
}

bool ACustomNavigationDebugActor::ShouldTickIfViewportsOnly() const
{
	return bAutoDetectBoxChanges;
}
