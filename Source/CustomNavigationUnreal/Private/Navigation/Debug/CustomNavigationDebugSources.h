// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationGeometryProvider.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"

/**
 * What ACustomNavigationDebugActor does the same way for its box and its mesh sources. The providers share no base
 * with GatherChanges, so the provider steps are templates.
 */
class FCustomNavDebugSources
{
public:
	/** A live actor of Owner's world other than Owner itself. */
	[[nodiscard]] static bool IsUsableSourceActor(const AActor& Owner, const AActor* Actor);

	/** Unregisters the provider if it is registered and clears Handle. */
	static void ReleaseProvider(UCustomNavigationWorldSubsystem* Subsystem, FCustomNavGeometryProviderHandle& Handle);

	/**
	 * Registers the provider, or invalidates what changed since the last call when it is registered already. Returns
	 * true when it was registered now.
	 */
	template <typename TProvider>
	static bool SyncProvider(UCustomNavigationWorldSubsystem& Subsystem, const TSharedRef<TProvider>& Provider,
		FCustomNavGeometryProviderHandle& Handle)
	{
		TArray<FBox> DirtyBounds;
		if (Handle.IsValid())
		{
			Provider->GatherChanges(DirtyBounds);
			// Provider contract: report the old and the new area of every change.
			for (const FBox& Bounds : DirtyBounds)
			{
				Subsystem.InvalidateGeometry(Bounds);
			}
			return false;
		}
		Handle = Subsystem.RegisterGeometryProvider(Provider);
		// Registration invalidated every region; only the provider's reported state has to catch up.
		Provider->GatherChanges(DirtyBounds);
		return true;
	}

	/** Drops the components that were destroyed. */
	template <typename TComponent> static void CompactRuntime(TArray<TWeakObjectPtr<TComponent>>& Components)
	{
		for (int32 Index = Components.Num() - 1; Index >= 0; --Index)
		{
			if (!Components[Index].IsValid())
			{
				Components.RemoveAtSwap(Index);
			}
		}
	}

	/** Returns false when Component is already in the list. */
	template <typename TComponent>
	[[nodiscard]] static bool AddRuntime(TArray<TWeakObjectPtr<TComponent>>& Components, TComponent* Component)
	{
		if (Components.Contains(Component))
		{
			return false;
		}
		Components.Add(Component);
		return true;
	}
};
