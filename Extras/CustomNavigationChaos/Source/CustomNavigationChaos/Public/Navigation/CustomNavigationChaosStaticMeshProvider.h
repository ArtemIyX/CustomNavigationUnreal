// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationStaticMeshProviderBase.h"

/**
 * Static mesh backend with simple collision: boxes, spheres, capsules and convex hulls of the body setup, scaled the
 * way the physics engine scales them (a sphere keeps its smallest scale, a capsule its largest radial one), plus the
 * complex triangles of the core provider where the collision source asks for them.
 *
 * Default works like the engine navmesh: complex collision when the body setup uses complex as simple, otherwise the
 * enabled simple shapes, falling back to complex collision when there are none (Info diagnostic). Every simple shape
 * is a closed convex solid and gets a solid volume, so a floor running through it does not stay walkable inside, while
 * the floor under a rounded or sloped bottom does. Tapered capsules and level sets are skipped (UnsupportedCollision
 * warning) unless complex collision is used instead.
 */
class CUSTOMNAVIGATIONCHAOS_API FCustomNavChaosStaticMeshProvider : public FCustomNavStaticMeshProviderBase
{
public:
	/** @param InDomain Key domain. Providers with the same domain and filter deduplicate a component they both see. */
	explicit FCustomNavChaosStaticMeshProvider(FName InDomain = GetDefaultDomain());

	[[nodiscard]] static FName GetDefaultDomain();

protected:
	virtual void ExtractGeometry(const FCustomNavStaticMeshSource& Source, FCustomNavStaticMeshGeometry& OutGeometry,
		FCustomNavDiagnostics& Diagnostics) override;
	virtual FBox ComputeLocalBounds(const FCustomNavStaticMeshSource& Source) override;
	virtual uint64 ComputeCollisionStamp(const FCustomNavStaticMeshSource& Source) const override;

private:
	[[nodiscard]] static bool UsesComplexAsSimple(const FCustomNavStaticMeshSource& Source);
	void ExtractDefault(const FCustomNavStaticMeshSource& Source, FCustomNavStaticMeshGeometry& OutGeometry,
		FCustomNavDiagnostics& Diagnostics);
	static void ExtractSimpleOnly(const FCustomNavStaticMeshSource& Source, FCustomNavStaticMeshGeometry& OutGeometry,
		FCustomNavDiagnostics& Diagnostics);
	static void ReportUnsupported(const FCustomNavStaticMeshSource& Source, FCustomNavDiagnostics& Diagnostics);
};
