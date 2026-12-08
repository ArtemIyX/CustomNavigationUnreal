// Created by Stalker7274

#include "Navigation/CustomNavigationMeshCollisionData.h"
#include "Navigation/CustomNavigationMeshTriangles.h"
#include "Navigation/CustomNavigationStaticMeshTriangleReader.h"
#include "Engine/StaticMesh.h"
#include "UObject/ObjectSaveContext.h"

#if WITH_EDITOR
void UCustomNavMeshCollisionData::Bake()
{
	UStaticMesh* Mesh = GetTypedOuter<UStaticMesh>();
	if (!Mesh || !FCustomNavStaticMeshTriangleReader::CanReadLive(*Mesh))
	{
		return;
	}
	FCustomNavMeshTriangles Triangles;
	// A failed read of a readable mesh means it has no collision triangles, so stale ones must go.
	if (!FCustomNavStaticMeshTriangleReader::ReadLive(*Mesh, Triangles))
	{
		Vertices.Reset();
		Indices.Reset();
		return;
	}
	Vertices = MoveTemp(Triangles.Vertices);
	Indices = MoveTemp(Triangles.Indices);
}

void UCustomNavMeshCollisionData::PreSave(FObjectPreSaveContext SaveContext)
{
	Super::PreSave(SaveContext);
	Bake();
}
#endif
