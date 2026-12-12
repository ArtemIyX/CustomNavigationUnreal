// Created by Stalker7274

#include "Navigation/CustomNavigationChaosStaticMeshProvider.h"
#include "Navigation/CustomNavigationSimpleCollision.h"
#include "Navigation/CustomNavigationSimpleCollisionParams.h"
#include "Navigation/CustomNavigationSimplePartsCache.h"
#include "Data/Struct/CustomNavigationStaticMeshSource.h"
// The Chaos shape headers behind this include call accessors deprecated in UE 5.6.
PRAGMA_DISABLE_DEPRECATION_WARNINGS
#include "PhysicsEngine/BodySetup.h"
PRAGMA_ENABLE_DEPRECATION_WARNINGS

FCustomNavChaosStaticMeshProvider::FCustomNavChaosStaticMeshProvider(const FName InDomain)
	: FCustomNavStaticMeshProviderBase(InDomain)
	, SimplePartsCache(MakeUnique<FCustomNavSimplePartsCache>())
{
}

FCustomNavChaosStaticMeshProvider::~FCustomNavChaosStaticMeshProvider() = default;

FName FCustomNavChaosStaticMeshProvider::GetDefaultDomain()
{
	static const FName DefaultDomain(TEXT("StaticMeshComponentChaos"));
	return DefaultDomain;
}

void FCustomNavChaosStaticMeshProvider::ExtractGeometry(const FCustomNavStaticMeshSource& Source,
	FCustomNavStaticMeshGeometry& OutGeometry, FCustomNavDiagnostics& Diagnostics)
{
	switch (Source.CollisionSource)
	{
		case ECustomNavMeshCollisionSource::ComplexOnly:
			ExtractComplex(Source, OutGeometry, Diagnostics);
			return;
		case ECustomNavMeshCollisionSource::SimpleOnly:
			ExtractSimpleOnly(Source, OutGeometry, Diagnostics);
			return;
		default:
			ExtractDefault(Source, OutGeometry, Diagnostics);
			return;
	}
}

FBox FCustomNavChaosStaticMeshProvider::ComputeLocalBounds(const FCustomNavStaticMeshSource& Source)
{
	FBox Bounds = ComputeComplexLocalBounds(Source);
	if (Source.BodySetup)
	{
		// Simple shapes may stick out of the render and complex bounds.
		Bounds += Source.BodySetup->AggGeom.CalcAABB(FTransform::Identity);
	}
	return Bounds;
}

uint64 FCustomNavChaosStaticMeshProvider::ComputeCollisionStamp(const FCustomNavStaticMeshSource& Source) const
{
	const uint64 ComplexStamp = FCustomNavStaticMeshProviderBase::ComputeCollisionStamp(Source);
	if (!Source.BodySetup)
	{
		return ComplexStamp;
	}
	// Editing simple collision in the mesh editor changes the element count, the enabled elements or the outline.
	const uint64 SimpleStamp = FCustomNavSimpleCollision::ComputeStamp(Source.BodySetup->AggGeom);
	return CityHash64WithSeed(reinterpret_cast<const char*>(&SimpleStamp), sizeof(SimpleStamp), ComplexStamp);
}

bool FCustomNavChaosStaticMeshProvider::ExtractsComplexOnly(const FCustomNavStaticMeshSource& Source) const
{
	if (Source.CollisionSource == ECustomNavMeshCollisionSource::ComplexOnly)
	{
		return true;
	}
	return Source.CollisionSource == ECustomNavMeshCollisionSource::Default && UsesComplexForDefault(Source);
}

bool FCustomNavChaosStaticMeshProvider::UsesComplexAsSimple(const FCustomNavStaticMeshSource& Source)
{
	return Source.BodySetup && Source.BodySetup->GetCollisionTraceFlag() == CTF_UseComplexAsSimple;
}

bool FCustomNavChaosStaticMeshProvider::UsesComplexForDefault(const FCustomNavStaticMeshSource& Source) const
{
	return UsesComplexAsSimple(Source) || !HasSimpleParts(Source);
}

bool FCustomNavChaosStaticMeshProvider::HasSimpleParts(const FCustomNavStaticMeshSource& Source) const
{
	if (!Source.BodySetup)
	{
		return false;
	}
	// The key is chosen before extraction; the shapes built here are cached and reused by AppendSimple.
	const TConstArrayView<FCustomNavConvexPart> Parts =
		SimplePartsCache->FindOrBuild(*Source.BodySetup, Source.ComponentToWorld.GetScale3D());
	return !Parts.IsEmpty();
}

void FCustomNavChaosStaticMeshProvider::ExtractDefault(const FCustomNavStaticMeshSource& Source,
	FCustomNavStaticMeshGeometry& OutGeometry, FCustomNavDiagnostics& Diagnostics)
{
	if (UsesComplexAsSimple(Source))
	{
		ExtractComplex(Source, OutGeometry, Diagnostics);
		return;
	}
	if (HasSimpleParts(Source))
	{
		AppendSimple(Source, OutGeometry);
		ReportUnsupported(Source, Diagnostics);
		return;
	}
	// No enabled simple shape: like the engine navmesh, the complex collision stands in for it.
	FCustomNavDiagnostics FallbackDiagnostics;
	if (ExtractComplex(Source, OutGeometry, FallbackDiagnostics))
	{
		Diagnostics.Add(ECustomNavDiagnosticSeverity::Info, ECustomNavDiagnosticCode::CollisionUnavailable,
			GetCollectStage(),
			FString::Printf(
				TEXT("%s has no enabled simple collision; complex collision used"), *DescribeSource(Source)),
			Source.Key.ToString());
		return;
	}
	Diagnostics.Append(FallbackDiagnostics);
	ReportUnsupported(Source, Diagnostics);
}

void FCustomNavChaosStaticMeshProvider::ExtractSimpleOnly(const FCustomNavStaticMeshSource& Source,
	FCustomNavStaticMeshGeometry& OutGeometry, FCustomNavDiagnostics& Diagnostics)
{
	AppendSimple(Source, OutGeometry);
	ReportUnsupported(Source, Diagnostics);
	if (OutGeometry.Indices.IsEmpty())
	{
		Diagnostics.Warning(ECustomNavDiagnosticCode::CollisionUnavailable, GetCollectStage(),
			FString::Printf(TEXT("%s has no usable simple collision"), *DescribeSource(Source)), Source.Key.ToString());
	}
}

void FCustomNavChaosStaticMeshProvider::ReportUnsupported(
	const FCustomNavStaticMeshSource& Source, FCustomNavDiagnostics& Diagnostics)
{
	const int32 NumUnsupported =
		Source.BodySetup ? FCustomNavSimpleCollision::CountUnsupportedElements(Source.BodySetup->AggGeom) : 0;
	if (NumUnsupported == 0)
	{
		return;
	}
	Diagnostics.Warning(ECustomNavDiagnosticCode::UnsupportedCollision, GetCollectStage(),
		FString::Printf(TEXT("%s: %d collision elements of an unsupported kind skipped (tapered capsule, level set)"),
			*DescribeSource(Source), NumUnsupported),
		Source.Key.ToString());
}

void FCustomNavChaosStaticMeshProvider::AppendSimple(
	const FCustomNavStaticMeshSource& Source, FCustomNavStaticMeshGeometry& OutGeometry)
{
	if (!Source.BodySetup)
	{
		return;
	}
	const FTransform& ComponentToWorld = Source.ComponentToWorld;
	const TConstArrayView<FCustomNavConvexPart> Parts =
		SimplePartsCache->FindOrBuild(*Source.BodySetup, ComponentToWorld.GetScale3D());
	FCustomNavSimpleCollision::AppendParts(
		Parts, FCustomNavSimpleCollisionParams{ComponentToWorld, Source.Area}, OutGeometry);
}
