// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationStaticMeshProviderBase.h"

/**
 * Core static mesh backend: the complex (per-poly) collision triangles of the mesh asset, read without the physics
 * engine (see FCustomNavStaticMeshTriangleReader), with the component's full world transform (location, rotation,
 * non-uniform and mirroring scale).
 *
 * Simple shapes (boxes, spheres, capsules, convex hulls) need a physics backend and are not read here: with
 * SimpleOnly, or Default on a mesh that uses simple collision as complex, the component gets a CollisionUnavailable
 * warning and contributes nothing. Enable the CustomNavigationChaos plugin for them; it registers a backend that
 * FCustomNavStaticMeshProviderFactories::CreateProvider then prefers over this one.
 */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavStaticMeshGeometryProvider : public FCustomNavStaticMeshProviderBase
{
public:
	/** @param InDomain Key domain. Providers with the same domain and filter deduplicate a component they both see. */
	explicit FCustomNavStaticMeshGeometryProvider(FName InDomain = GetDefaultDomain());

	[[nodiscard]] static FName GetDefaultDomain();

protected:
	virtual void ExtractGeometry(const FCustomNavStaticMeshSource& Source, FCustomNavStaticMeshGeometry& OutGeometry,
		FCustomNavDiagnostics& Diagnostics) override;
	virtual bool ExtractsComplexOnly(const FCustomNavStaticMeshSource& Source) const override;

private:
	[[nodiscard]] static bool NeedsSimpleShapes(const FCustomNavStaticMeshSource& Source);
};
