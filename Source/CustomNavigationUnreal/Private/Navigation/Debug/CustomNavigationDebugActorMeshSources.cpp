// Created by Stalker7274

#include "Navigation/Debug/CustomNavigationDebugActor.h"
#include "Navigation/CustomNavigationStaticMeshProviderBase.h"
#include "Navigation/CustomNavigationStaticMeshProviderFactories.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Navigation/Debug/CustomNavigationDebugSources.h"
#include "Components/StaticMeshComponent.h"

void ACustomNavigationDebugActor::RegisterMeshActor(AActor* Actor)
{
	if (!FCustomNavDebugSources::IsUsableSourceActor(*this, Actor) || MeshSourceActors.Contains(Actor))
	{
		return;
	}
	// MeshSourceActors is saved: record the change for undo and mark the level dirty in the editor.
	Modify();
	MeshSourceActors.Add(Actor);
	BuildNavigation();
}

void ACustomNavigationDebugActor::UnregisterMeshActor(AActor* Actor)
{
	if (!MeshSourceActors.Contains(Actor))
	{
		return;
	}
	Modify();
	MeshSourceActors.Remove(Actor);
	BuildNavigation();
}

void ACustomNavigationDebugActor::RegisterMeshComponent(UStaticMeshComponent* Component)
{
	if (!IsValid(Component) || Component->GetWorld() != GetWorld())
	{
		return;
	}
	if (FCustomNavDebugSources::AddRuntime(RuntimeMeshes, Component))
	{
		BuildNavigation();
	}
}

void ACustomNavigationDebugActor::UnregisterMeshComponent(UStaticMeshComponent* Component)
{
	if (RuntimeMeshes.Remove(Component) == 0)
	{
		return;
	}
	BuildNavigation();
}

void ACustomNavigationDebugActor::RefreshMeshSources(UCustomNavigationWorldSubsystem& Subsystem)
{
	FCustomNavDebugSources::CompactRuntime(RuntimeMeshes);
	TSet<UStaticMeshComponent*> WantedComponents;
	CollectWantedMeshes(WantedComponents);
	if (WantedComponents.Num() == 0)
	{
		// Same as the boxes: no empty provider stays registered.
		ReleaseMeshProvider(&Subsystem);
		return;
	}
	if (!MeshProvider.IsValid())
	{
		// A unique domain per actor, so two debug actors with different filters never report conflicting keys. The
		// backend is the best registered one: simple collision when the CustomNavigationChaos plugin is enabled.
		MeshProvider = FCustomNavStaticMeshProviderFactories::CreateProvider(
			FName(*FString::Printf(TEXT("DebugMeshes_%s"), *GetPathName())));
	}
	MeshProvider->SetFilter(MeshFilter);
	MeshProvider->SetReportsGeometryChanges(bAutoDetectBoxChanges);
	SyncMeshRegistrations(WantedComponents);

	if (FCustomNavDebugSources::SyncProvider(Subsystem, MeshProvider.ToSharedRef(), MeshProviderHandle))
	{
		UE_LOG(LogCustomNavigation, Verbose, TEXT("%s: mesh provider registered with %d components"), *GetName(),
			MeshProvider->NumComponents());
	}
}

void ACustomNavigationDebugActor::CollectWantedMeshes(TSet<UStaticMeshComponent*>& OutComponents) const
{
	OutComponents.Reset();
	const UWorld* World = GetWorld();
	TArray<UStaticMeshComponent*> ActorComponents;
	for (const AActor* Actor : MeshSourceActors)
	{
		if (!FCustomNavDebugSources::IsUsableSourceActor(*this, Actor))
		{
			continue;
		}
		Actor->GetComponents<UStaticMeshComponent>(ActorComponents);
		for (UStaticMeshComponent* Component : ActorComponents)
		{
			// Unsupported components would leave a registered provider with nothing to contribute.
			if (FCustomNavStaticMeshProviderBase::IsSupportedComponent(Component))
			{
				OutComponents.Add(Component);
			}
		}
	}
	for (const TWeakObjectPtr<UStaticMeshComponent>& Component : RuntimeMeshes)
	{
		if (FCustomNavStaticMeshProviderBase::IsSupportedComponent(Component.Get()) && Component->GetWorld() == World)
		{
			OutComponents.Add(Component.Get());
		}
	}
}

void ACustomNavigationDebugActor::SyncMeshRegistrations(const TSet<UStaticMeshComponent*>& WantedComponents)
{
	TArray<UStaticMeshComponent*> RegisteredComponents;
	MeshProvider->GetRegisteredComponents(RegisteredComponents);
	for (const UStaticMeshComponent* Component : RegisteredComponents)
	{
		if (!WantedComponents.Contains(Component))
		{
			// Component comes from the provider's own list, so it is always registered.
			ensure(MeshProvider->UnregisterComponent(Component));
		}
	}
	for (UStaticMeshComponent* Component : WantedComponents)
	{
		if (!MeshProvider->IsRegistered(Component) && !MeshProvider->RegisterComponent(Component))
		{
			// Components being destroyed are refused; checked again on every refresh.
			UE_LOG(LogCustomNavigation, Verbose, TEXT("%s: mesh component %s was not registered"), *GetName(),
				*GetNameSafe(Component));
		}
	}
}

void ACustomNavigationDebugActor::ReleaseMeshProvider(UCustomNavigationWorldSubsystem* Subsystem)
{
	FCustomNavDebugSources::ReleaseProvider(Subsystem, MeshProviderHandle);
	MeshProvider.Reset();
}
