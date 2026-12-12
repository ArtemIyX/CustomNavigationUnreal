// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

class FCustomNavStaticMeshProviderBase;
class ICustomNavStaticMeshProviderFactory;

/** Registry of the static mesh backends (ICustomNavStaticMeshProviderFactory). Game thread only. */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavStaticMeshProviderFactories
{
public:
	/**
	 * Provider of the registered backend with the highest priority, or the core complex-collision provider when no
	 * backend is registered.
	 * @param Domain Key domain; NAME_None for the backend's own default.
	 */
	[[nodiscard]] static TSharedRef<FCustomNavStaticMeshProviderBase> CreateProvider(FName Domain = NAME_None);

	/** Registered backend with the highest priority, or nullptr. */
	[[nodiscard]] static ICustomNavStaticMeshProviderFactory* FindBestFactory();

	static void Register(ICustomNavStaticMeshProviderFactory& Factory);
	static void Unregister(ICustomNavStaticMeshProviderFactory& Factory);
};
