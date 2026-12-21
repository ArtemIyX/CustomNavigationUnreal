// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationRegionMesh.h"
#include "Data/Struct/CustomNavigationRetainedMesh.h"

/**
 * Meshes that were replaced or removed while readers may still hold them. Only weak references are kept, so the runtime
 * never extends their lifetime. Guarded by the lock of FCustomNavRuntimeState.
 */
class FCustomNavRetainedMeshes
{
public:
	using FByteCount = int64;

	explicit FCustomNavRetainedMeshes(FByteCount InMaxBytes);

	/** Remembers a mesh that stops being current. Bytes is its size, measured when it was published. */
	void Retire(const FCustomNavRegionMeshPtr& Mesh, const FCustomNavMeshAllocationSizes& Bytes);
	/** Forgets meshes nobody holds any more and returns true while those still held stay below the limit. */
	[[nodiscard]] bool HasRoom();
	/** Bytes of the retired meshes a reader still holds. */
	[[nodiscard]] FByteCount CountBytes() const;

private:
	/** Forgets meshes nobody holds any more. */
	void Prune();

	TArray<FCustomNavRetainedMesh> Meshes;
	const FByteCount MaxBytes;
};
