// Created by Stalker7274

#include "Navigation/CustomNavigationStaticMeshProviderBase.h"
#include "Navigation/CustomNavigationConvexHull.h"
#include "Navigation/CustomNavigationStaticMeshTriangleReader.h"
#include "Engine/StaticMesh.h"

bool FCustomNavStaticMeshProviderBase::ExtractComplex(const FCustomNavStaticMeshSource& Source,
	FCustomNavStaticMeshGeometry& OutGeometry, FCustomNavDiagnostics& Diagnostics)
{
	if (!Source.Mesh)
	{
		Diagnostics.Warning(ECustomNavDiagnosticCode::CollisionUnavailable, GetCollectStage(),
			FString::Printf(TEXT("%s has no static mesh"), *DescribeSource(Source)), Source.Key.ToString());
		return false;
	}
	const FCachedTriangles& Cached = FindTriangles(*Source.Mesh);
	if (Cached.Status != ECustomNavMeshTriangleStatus::Success)
	{
		ReportTriangleStatus(Source, Cached.Status, Diagnostics);
		return false;
	}
	AppendWorldTriangles(Cached.Triangles, Source.ComponentToWorld, OutGeometry);
	if (Source.Area == CustomNavigation::Area::Null)
	{
		AppendObstacleVolume(OutGeometry);
	}
	return true;
}

FBox FCustomNavStaticMeshProviderBase::ComputeComplexLocalBounds(const FCustomNavStaticMeshSource& Source)
{
	if (!Source.Mesh)
	{
		return FBox(ForceInit);
	}
	return FindTriangles(*Source.Mesh).Triangles.Bounds;
}

const FCustomNavStaticMeshProviderBase::FCachedTriangles& FCustomNavStaticMeshProviderBase::FindTriangles(
	UStaticMesh& Mesh)
{
	const uint64 Stamp = FCustomNavStaticMeshTriangleReader::ComputeStamp(Mesh);
	FCachedTriangles& Cached = TrianglesByMesh.FindOrAdd(FObjectKey(&Mesh));
	if (Cached.Stamp == Stamp && Stamp != 0)
	{
		return Cached;
	}
	Cached.Triangles = FCustomNavMeshTriangles();
	Cached.Status = FCustomNavStaticMeshTriangleReader::Read(Mesh, Cached.Triangles);
	// A mesh still being built is read again next time, whatever its stamp says.
	Cached.Stamp = Cached.Status == ECustomNavMeshTriangleStatus::Compiling ? 0 : Stamp;
	return Cached;
}

void FCustomNavStaticMeshProviderBase::AppendWorldTriangles(const FCustomNavMeshTriangles& Triangles,
	const FTransform& ComponentToWorld, FCustomNavStaticMeshGeometry& OutGeometry)
{
	const int32 FirstVertex = OutGeometry.Vertices.Num();
	OutGeometry.Vertices.Reserve(FirstVertex + Triangles.Vertices.Num());
	for (const FVector3f& Vertex : Triangles.Vertices)
	{
		OutGeometry.Vertices.Add(ComponentToWorld.TransformPosition(FVector(Vertex)));
	}
	// A mirroring transform turns every triangle inside out; swapping two corners turns it back.
	const bool bIsMirrored = ComponentToWorld.GetDeterminant() < 0.0;
	const int32 SecondCorner = bIsMirrored ? 2 : 1;
	const int32 ThirdCorner = bIsMirrored ? 1 : 2;
	OutGeometry.Indices.Reserve(OutGeometry.Indices.Num() + Triangles.Indices.Num());
	for (int32 First = 0; First + 2 < Triangles.Indices.Num(); First += 3)
	{
		OutGeometry.Indices.Add(FirstVertex + Triangles.Indices[First]);
		OutGeometry.Indices.Add(FirstVertex + Triangles.Indices[First + SecondCorner]);
		OutGeometry.Indices.Add(FirstVertex + Triangles.Indices[First + ThirdCorner]);
	}
}

void FCustomNavStaticMeshProviderBase::AppendObstacleVolume(FCustomNavStaticMeshGeometry& InOutGeometry)
{
	// Obstacle-only triangles are rasterized as unwalkable spans, but a floor running through a hollow mesh between
	// them would stay walkable; the volume over the mesh's outline removes it.
	static constexpr int32 MinHullPoints = 3;
	TArray<FVector2D> Points;
	Points.Reserve(InOutGeometry.Vertices.Num());
	FCustomNavSolidVolume Volume;
	Volume.MinZ = TNumericLimits<double>::Max();
	Volume.MaxZ = TNumericLimits<double>::Lowest();
	for (const FVector& Vertex : InOutGeometry.Vertices)
	{
		Points.Add(FVector2D(Vertex.X, Vertex.Y));
		Volume.MinZ = FMath::Min(Volume.MinZ, Vertex.Z);
		Volume.MaxZ = FMath::Max(Volume.MaxZ, Vertex.Z);
	}
	FCustomNavConvexHull::Compute(Points, Volume.Footprint);
	if (Volume.Footprint.Num() < MinHullPoints || Volume.MaxZ <= Volume.MinZ)
	{
		return;
	}
	Volume.bSolidTop = true;
	InOutGeometry.SolidVolumes.Add(MoveTemp(Volume));
}

void FCustomNavStaticMeshProviderBase::ReportTriangleStatus(const FCustomNavStaticMeshSource& Source,
	const ECustomNavMeshTriangleStatus Status, FCustomNavDiagnostics& Diagnostics)
{
	const FString Name = DescribeSource(Source);
	FString Message;
	switch (Status)
	{
		case ECustomNavMeshTriangleStatus::Compiling:
			Message =
				FString::Printf(TEXT("%s is still being built; its collision is used once the build finishes"), *Name);
			break;
		case ECustomNavMeshTriangleStatus::NotBaked:
			Message = FString::Printf(
				TEXT("%s has no complex collision triangles in this cooked build: add the Custom "
					 "Navigation Collision Data asset user data to the mesh or enable Allow CPU Access"),
				*Name);
			break;
		default:
			Message = FString::Printf(TEXT("%s has no complex collision triangles"), *Name);
			break;
	}
	Diagnostics.Warning(
		ECustomNavDiagnosticCode::CollisionUnavailable, GetCollectStage(), MoveTemp(Message), Source.Key.ToString());
}
