// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleInterface.h"

class FCustomNavChaosProviderFactory;

/** Registers the simple collision backend with CustomNavigationUnreal while the module is loaded. */
class FCustomNavigationChaosModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

private:
	TUniquePtr<FCustomNavChaosProviderFactory> Factory;
};
