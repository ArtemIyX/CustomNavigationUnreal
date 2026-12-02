// Created by Stalker7274

#include "Navigation/Debug/CustomNavigationDebugActor.h"
#include "Navigation/CustomNavigationBoxGeometryProvider.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Components/BoxComponent.h"

void ACustomNavigationDebugActor::RegisterBoxActor(AActor* Actor)
{
	if (!IsValid(Actor) || Actor == this)
	{
		return;
	}
	BoxSourceActors.AddUnique(Actor);
	BuildNavigation();
}

void ACustomNavigationDebugActor::UnregisterBoxActor(AActor* Actor)
{
	BoxSourceActors.Remove(Actor);
	BuildNavigation();
}

void ACustomNavigationDebugActor::RegisterBoxComponent(UBoxComponent* Box)
{
	if (!IsValid(Box) || Box == BuildVolume)
	{
		return;
	}
	RuntimeBoxes.AddUnique(Box);
	BuildNavigation();
}

void ACustomNavigationDebugActor::UnregisterBoxComponent(UBoxComponent* Box)
{
	RuntimeBoxes.Remove(Box);
	BuildNavigation();
}

void ACustomNavigationDebugActor::RefreshBoxSources(UCustomNavigationWorldSubsystem& Subsystem)
{
	TArray<UBoxComponent*> WantedBoxes;
	CollectWantedBoxes(WantedBoxes);
	if (WantedBoxes.Num() == 0 && !BoxProvider.IsValid())
	{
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
		BoxProvider->GatherChanges(AlreadyInvalidated);
		return;
	}
	InvalidateChangedBoxes(Subsystem);
}

void ACustomNavigationDebugActor::CollectWantedBoxes(TArray<UBoxComponent*>& OutBoxes) const
{
	OutBoxes.Reset();
	for (const AActor* Actor : BoxSourceActors)
	{
		if (!IsValid(Actor) || Actor == this)
		{
			continue;
		}
		TArray<UBoxComponent*> ActorBoxes;
		Actor->GetComponents<UBoxComponent>(ActorBoxes);
		OutBoxes.Append(ActorBoxes);
	}
	for (const TWeakObjectPtr<UBoxComponent>& Box : RuntimeBoxes)
	{
		if (Box.IsValid())
		{
			OutBoxes.AddUnique(Box.Get());
		}
	}
	OutBoxes.Remove(BuildVolume);
}

void ACustomNavigationDebugActor::SyncBoxRegistrations(const TArray<UBoxComponent*>& WantedBoxes)
{
	TArray<UBoxComponent*> RegisteredBoxes;
	BoxProvider->GetRegisteredBoxes(RegisteredBoxes);
	for (const UBoxComponent* Box : RegisteredBoxes)
	{
		if (!WantedBoxes.Contains(Box))
		{
			BoxProvider->UnregisterBox(Box);
		}
	}
	for (UBoxComponent* Box : WantedBoxes)
	{
		BoxProvider->RegisterBox(Box);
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

void ACustomNavigationDebugActor::UpdateTickInterval()
{
	SetActorTickInterval(BoxPollInterval);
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
}

bool ACustomNavigationDebugActor::ShouldTickIfViewportsOnly() const
{
	return bAutoDetectBoxChanges;
}
