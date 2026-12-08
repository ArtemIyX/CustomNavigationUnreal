// Created by Stalker7274

#include "Navigation/CustomNavigationStaticMeshProviderFactories.h"
#include "Navigation/CustomNavigationStaticMeshGeometryProvider.h"
#include "Navigation/CustomNavigationStaticMeshProviderFactory.h"
#include "Features/IModularFeatures.h"

FName ICustomNavStaticMeshProviderFactory::GetModularFeatureName()
{
	static const FName FeatureName(TEXT("CustomNavigationStaticMeshProviderFactory"));
	return FeatureName;
}

TSharedRef<FCustomNavStaticMeshProviderBase> FCustomNavStaticMeshProviderFactories::CreateProvider(const FName Domain)
{
	if (const ICustomNavStaticMeshProviderFactory* Factory = FindBestFactory())
	{
		return Factory->CreateProvider(Domain);
	}
	const FName CoreDomain = Domain.IsNone() ? FCustomNavStaticMeshGeometryProvider::GetDefaultDomain() : Domain;
	return MakeShared<FCustomNavStaticMeshGeometryProvider>(CoreDomain);
}

ICustomNavStaticMeshProviderFactory* FCustomNavStaticMeshProviderFactories::FindBestFactory()
{
	const TArray<ICustomNavStaticMeshProviderFactory*> Factories =
		IModularFeatures::Get().GetModularFeatureImplementations<ICustomNavStaticMeshProviderFactory>(
			ICustomNavStaticMeshProviderFactory::GetModularFeatureName());
	ICustomNavStaticMeshProviderFactory* Best = nullptr;
	for (ICustomNavStaticMeshProviderFactory* Factory : Factories)
	{
		if (Factory && (!Best || Factory->GetPriority() > Best->GetPriority()))
		{
			Best = Factory;
		}
	}
	return Best;
}

void FCustomNavStaticMeshProviderFactories::Register(ICustomNavStaticMeshProviderFactory& Factory)
{
	IModularFeatures::Get().RegisterModularFeature(
		ICustomNavStaticMeshProviderFactory::GetModularFeatureName(), &Factory);
}

void FCustomNavStaticMeshProviderFactories::Unregister(ICustomNavStaticMeshProviderFactory& Factory)
{
	IModularFeatures::Get().UnregisterModularFeature(
		ICustomNavStaticMeshProviderFactory::GetModularFeatureName(), &Factory);
}
