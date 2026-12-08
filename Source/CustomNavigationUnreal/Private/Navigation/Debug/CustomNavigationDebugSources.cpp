// Created by Stalker7274

#include "Navigation/Debug/CustomNavigationDebugSources.h"
#include "GameFramework/Actor.h"

bool FCustomNavDebugSources::IsUsableSourceActor(const AActor& Owner, const AActor* Actor)
{
	// Another world's sources would add geometry at their coordinates to this world's mesh (several PIE worlds).
	return IsValid(Actor) && Actor != &Owner && Actor->GetWorld() == Owner.GetWorld();
}

void FCustomNavDebugSources::ReleaseProvider(
	UCustomNavigationWorldSubsystem* Subsystem, FCustomNavGeometryProviderHandle& Handle)
{
	if (Subsystem && Handle.IsValid())
	{
		Subsystem->UnregisterGeometryProvider(Handle);
	}
	Handle.Reset();
}
