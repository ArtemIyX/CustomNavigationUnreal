// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationStaticMeshGeometry.h"
#include "Navigation/CustomNavigationStaticMeshProviderBase.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * Static mesh backend whose collision is a triangle list chosen by the test, so collection can be checked on sizes and
 * shapes no engine asset has.
 */
class FCustomNavTestMeshProvider final : public FCustomNavStaticMeshProviderBase
{
public:
	FCustomNavTestMeshProvider();

	/** Component-space geometry of every registered component. Counts as a mesh change. */
	void SetGeometry(FCustomNavStaticMeshGeometry InGeometry);

protected:
	virtual void ExtractGeometry(const FCustomNavStaticMeshSource& Source, FCustomNavStaticMeshGeometry& OutGeometry,
		FCustomNavDiagnostics& Diagnostics) override;
	[[nodiscard]] virtual FBox ComputeLocalBounds(const FCustomNavStaticMeshSource& Source) override;
	[[nodiscard]] virtual uint64 ComputeCollisionStamp(const FCustomNavStaticMeshSource& Source) const override;

private:
	FCustomNavStaticMeshGeometry LocalGeometry;
	FBox LocalBounds = FBox(ForceInit);
	uint64 Stamp = 0;
};

#endif
