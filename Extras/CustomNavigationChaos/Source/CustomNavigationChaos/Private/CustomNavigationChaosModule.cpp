// Created by Stalker7274

#include "CustomNavigationChaosModule.h"
#include "Navigation/CustomNavigationChaosProviderFactory.h"
#include "Navigation/CustomNavigationStaticMeshProviderFactories.h"
#include "Modules/ModuleManager.h"

void FCustomNavigationChaosModule::StartupModule()
{
	Factory = MakeUnique<FCustomNavChaosProviderFactory>();
	FCustomNavStaticMeshProviderFactories::Register(*Factory);
}

void FCustomNavigationChaosModule::ShutdownModule()
{
	if (Factory)
	{
		FCustomNavStaticMeshProviderFactories::Unregister(*Factory);
		Factory.Reset();
	}
}

IMPLEMENT_MODULE(FCustomNavigationChaosModule, CustomNavigationChaos)
