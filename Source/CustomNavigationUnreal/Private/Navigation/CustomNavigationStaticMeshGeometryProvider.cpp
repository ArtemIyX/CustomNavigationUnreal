// Created by Stalker7274

#include "Navigation/CustomNavigationStaticMeshGeometryProvider.h"
#include "Navigation/CustomNavigationBodySetupFields.h"
#include "Navigation/CustomNavigationStaticMeshSource.h"

FCustomNavStaticMeshGeometryProvider::FCustomNavStaticMeshGeometryProvider(const FName InDomain)
	: FCustomNavStaticMeshProviderBase(InDomain)
{
}

FName FCustomNavStaticMeshGeometryProvider::GetDefaultDomain()
{
	static const FName DefaultDomain(TEXT("StaticMeshComponent"));
	return DefaultDomain;
}

void FCustomNavStaticMeshGeometryProvider::ExtractGeometry(const FCustomNavStaticMeshSource& Source,
	FCustomNavStaticMeshGeometry& OutGeometry, FCustomNavDiagnostics& Diagnostics)
{
	if (NeedsSimpleShapes(Source))
	{
		Diagnostics.Warning(ECustomNavDiagnosticCode::CollisionUnavailable, GetCollectStage(),
			FString::Printf(TEXT("%s: simple collision needs the CustomNavigationChaos plugin; nothing is used"),
				*DescribeSource(Source)),
			Source.Key.ToString());
		return;
	}
	ExtractComplex(Source, OutGeometry, Diagnostics);
}

bool FCustomNavStaticMeshGeometryProvider::ExtractsComplexOnly(const FCustomNavStaticMeshSource& Source) const
{
	return !NeedsSimpleShapes(Source);
}

bool FCustomNavStaticMeshGeometryProvider::NeedsSimpleShapes(const FCustomNavStaticMeshSource& Source)
{
	if (Source.CollisionSource == ECustomNavMeshCollisionSource::SimpleOnly)
	{
		return true;
	}
	return Source.CollisionSource == ECustomNavMeshCollisionSource::Default
		&& FCustomNavBodySetupFields::UsesSimpleAsComplex(Source.BodySetup);
}
