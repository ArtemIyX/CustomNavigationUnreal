// Created by Stalker7274

#include "Runtime/CustomNavigationRetainedMeshes.h"

FCustomNavRetainedMeshes::FCustomNavRetainedMeshes(const FByteCount InMaxBytes)
	: MaxBytes(InMaxBytes)
{
}

void FCustomNavRetainedMeshes::Retire(const FCustomNavRegionMeshPtr& Mesh, const FCustomNavMeshAllocationSizes& Bytes)
{
	if (!Mesh.IsValid())
	{
		return;
	}
	// Pruned here too, so a runtime that never reaches the limit check does not collect expired entries.
	Prune();
	FCustomNavRetainedMesh& Retained = Meshes.AddDefaulted_GetRef();
	Retained.Mesh = Mesh;
	Retained.DetourMesh = Mesh->DetourMesh;
	Retained.Bytes = Bytes;
}

bool FCustomNavRetainedMeshes::HasRoom()
{
	Prune();
	return CountBytes() < MaxBytes;
}

void FCustomNavRetainedMeshes::Prune()
{
	for (int32 Index = Meshes.Num() - 1; Index >= 0; --Index)
	{
		FCustomNavRetainedMesh& Retained = Meshes[Index];
		if (Retained.Mesh.IsValid())
		{
			continue;
		}
		if (!Retained.DetourMesh.IsValid())
		{
			Meshes.RemoveAtSwap(Index, EAllowShrinking::No);
			continue;
		}
		// The weak region reference can keep MakeShared storage allocated after its destructor runs.
		Retained.Mesh.Reset();
	}
}

FCustomNavRetainedMeshes::FByteCount FCustomNavRetainedMeshes::CountBytes() const
{
	FByteCount Bytes = 0;
	for (const FCustomNavRetainedMesh& Retained : Meshes)
	{
		// The enclosing mesh holds its native mesh too, but native readers may outlive the enclosing mesh.
		if (Retained.DetourMesh.IsValid())
		{
			Bytes += Retained.Bytes.NativeBytes;
		}
		if (Retained.Mesh.IsValid())
		{
			Bytes += Retained.Bytes.RegionBytes;
		}
	}
	return Bytes;
}
