// Created by Stalker7274

#include "Navigation/CustomNavigationChaosStaticMeshProvider.h"
#include "Navigation/CustomNavigationSimpleCollision.h"
#include "Navigation/CustomNavigationSimpleCollisionParams.h"
#include "Navigation/CustomNavigationStaticMeshSource.h"
#include "PhysicsEngine/BodySetup.h"

FCustomNavChaosStaticMeshProvider::FCustomNavChaosStaticMeshProvider(const FName InDomain)
	: FCustomNavStaticMeshProviderBase(InDomain)
{
}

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
	// Editing simple collision in the mesh editor changes the element count or the outline of the shapes.
	const FKAggregateGeom& AggGeom = Source.BodySetup->AggGeom;
	const FBox Box = AggGeom.CalcAABB(FTransform::Identity);
	const double Values[] = {
		static_cast<double>(AggGeom.GetElementCount()),
		Box.Min.X,
		Box.Min.Y,
		Box.Min.Z,
		Box.Max.X,
		Box.Max.Y,
		Box.Max.Z,
	};
	return CityHash64WithSeed(reinterpret_cast<const char*>(Values), sizeof(Values), ComplexStamp);
}

bool FCustomNavChaosStaticMeshProvider::UsesComplexAsSimple(const FCustomNavStaticMeshSource& Source)
{
	return Source.BodySetup && Source.BodySetup->GetCollisionTraceFlag() == CTF_UseComplexAsSimple;
}

void FCustomNavChaosStaticMeshProvider::ExtractDefault(const FCustomNavStaticMeshSource& Source,
	FCustomNavStaticMeshGeometry& OutGeometry, FCustomNavDiagnostics& Diagnostics)
{
	if (UsesComplexAsSimple(Source))
	{
		ExtractComplex(Source, OutGeometry, Diagnostics);
		return;
	}
	FCustomNavSimpleCollision::Extract(
		FCustomNavSimpleCollisionParams{Source.BodySetup, Source.ComponentToWorld, Source.Area}, OutGeometry);
	if (!OutGeometry.Indices.IsEmpty())
	{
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
	FCustomNavSimpleCollision::Extract(
		FCustomNavSimpleCollisionParams{Source.BodySetup, Source.ComponentToWorld, Source.Area}, OutGeometry);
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
