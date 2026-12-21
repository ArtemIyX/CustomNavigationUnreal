// Created by Stalker7274

#include "Runtime/CustomNavigationRetainedMeshes.h"

FCustomNavRetainedMeshes::FCustomNavRetainedMeshes(const FByteCount InMaxBytes)
	: MaxBytes(InMaxBytes)
{
}

void FCustomNavRetainedMeshes::Retire(const FCustomNavRegionMeshPtr& Mesh, const FByteCount Bytes)
{
	if (!Mesh.IsValid())
	{
		return;
	}
	// Pruned here too, so a runtime that never reaches the limit check does not collect expired entries.
	Prune();
	FCustomNavRetainedMesh& Retained = Meshes.AddDefaulted_GetRef();
	Retained.Mesh = Mesh;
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
		if (!Meshes[Index].Mesh.IsValid())
		{
			Meshes.RemoveAtSwap(Index, EAllowShrinking::No);
		}
	}
}

FCustomNavRetainedMeshes::FByteCount FCustomNavRetainedMeshes::CountBytes() const
{
	FByteCount Bytes = 0;
	for (const FCustomNavRetainedMesh& Retained : Meshes)
	{
		if (Retained.Mesh.IsValid())
		{
			Bytes += Retained.Bytes;
		}
	}
	return Bytes;
}
