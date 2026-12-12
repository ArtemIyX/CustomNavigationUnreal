// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Features/IModularFeature.h"

class FCustomNavStaticMeshProviderBase;

/**
 * A static mesh backend another module offers. The module registers it in StartupModule with
 * FCustomNavStaticMeshProviderFactories::Register and unregisters it in ShutdownModule; the core then creates its
 * providers instead of the built-in complex-collision one. Chaos simple collision (the CustomNavigationChaos plugin),
 * a Box3D or a custom physics backend all plug in this way.
 */
class CUSTOMNAVIGATIONUNREAL_API ICustomNavStaticMeshProviderFactory : public IModularFeature
{
public:
	virtual ~ICustomNavStaticMeshProviderFactory() = default;

	[[nodiscard]] static FName GetModularFeatureName();

	/** Short name for logs, such as "Chaos". */
	[[nodiscard]] virtual FName GetBackendName() const = 0;
	/** The registered factory with the highest priority is used. */
	[[nodiscard]] virtual int32 GetPriority() const = 0;
	/** @param Domain Key domain; NAME_None for the backend's own default. */
	[[nodiscard]] virtual TSharedRef<FCustomNavStaticMeshProviderBase> CreateProvider(FName Domain) const = 0;
};
