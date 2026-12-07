// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationStaticMeshProviderFactory.h"

/** Creates FCustomNavChaosStaticMeshProvider for FCustomNavStaticMeshProviderFactories::CreateProvider. */
class FCustomNavChaosProviderFactory final : public ICustomNavStaticMeshProviderFactory
{
public:
	virtual FName GetBackendName() const override;
	virtual int32 GetPriority() const override;
	virtual TSharedRef<FCustomNavStaticMeshProviderBase> CreateProvider(FName Domain) const override;

private:
	/** Above the core provider, which is used only when no factory is registered; room left for other backends. */
	static constexpr int32 Priority = 100;
};
