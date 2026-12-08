// Created by Stalker7274

#include "Navigation/CustomNavigationChaosProviderFactory.h"
#include "Navigation/CustomNavigationChaosStaticMeshProvider.h"

FName FCustomNavChaosProviderFactory::GetBackendName() const
{
	static const FName BackendName(TEXT("Chaos"));
	return BackendName;
}

int32 FCustomNavChaosProviderFactory::GetPriority() const
{
	return FCustomNavChaosProviderFactory::Priority;
}

TSharedRef<FCustomNavStaticMeshProviderBase> FCustomNavChaosProviderFactory::CreateProvider(const FName Domain) const
{
	const FName ProviderDomain = Domain.IsNone() ? FCustomNavChaosStaticMeshProvider::GetDefaultDomain() : Domain;
	return MakeShared<FCustomNavChaosStaticMeshProvider>(ProviderDomain);
}
