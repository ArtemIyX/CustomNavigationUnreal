// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/CustomNavigationTypes.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"

/**
 * Receives geometry from providers. All data is copied in; providers keep ownership of their buffers.
 *
 * Duplicate handling (by FCustomNavSourceKey):
 *  - same key, same revision and same payload  -> kept once (Info diagnostic);
 *  - same key, different payload, different provider priority -> higher priority wins (Warning);
 *  - same key, different payload, same priority -> conflict Error, collection fails.
 *
 * Triangle winding contract: triangles are given in Unreal world space and a walkable upward face
 * has a +Z normal by the right-hand rule, i.e. FVector::CrossProduct(B - A, C - A).Z > 0.
 */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavGeometryCollector
{
public:
	explicit FCustomNavGeometryCollector(FCustomNavDiagnostics& InDiagnostics) : Diagnostics(InDiagnostics) {}

	/**
	 * Copies one source chunk. Returns false and records an error for malformed chunks
	 * (index count not a multiple of 3, area count mismatch) or an unresolvable key conflict.
	 */
	bool AddChunk(const FCustomNavSourceKey& Key, uint64 Revision,
	              TConstArrayView<FVector> Vertices, TConstArrayView<int32> Indices,
	              TConstArrayView<uint8> TriangleAreas = TConstArrayView<uint8>());

	/** Like AddChunk, plus closed solids of the source whose inside must never become walkable. */
	bool AddChunkWithVolumes(const FCustomNavSourceKey& Key, uint64 Revision, TConstArrayView<FVector> Vertices,
		TConstArrayView<int32> Indices, TConstArrayView<uint8> TriangleAreas,
		TConstArrayView<FCustomNavSolidVolume> SolidVolumes);

	/** Convenience: axis-aligned box (12 triangles, outward winding, top face walkable). */
	bool AddBox(const FCustomNavSourceKey& Key, uint64 Revision, const FBox& Box, uint8 Area = CustomNavigation::Area::Walkable);

	/**
	 * Convenience: box with any transform (rotation, non-uniform and mirroring scale), Extent unscaled as in UBoxComponent.
	 * 12 triangles with outward winding. When one box axis is vertical, the inside of the box is also added as a solid volume.
	 */
	bool AddOrientedBox(const FCustomNavSourceKey& Key, uint64 Revision, const FTransform& BoxToWorld,
		const FVector& Extent, uint8 Area = CustomNavigation::Area::Walkable);

	/** Convenience: horizontal rectangle at Center.Z facing up. */
	bool AddPlane(const FCustomNavSourceKey& Key, uint64 Revision, const FVector& Center, const FVector2D& HalfExtent, uint8 Area = CustomNavigation::Area::Walkable);

	const TArray<FCustomNavGeometryChunk>& GetChunks() const { return Chunks; }
	TArray<FCustomNavGeometryChunk>& GetChunksMutable() { return Chunks; }
	bool HasConflict() const { return bHasConflict; }

	/** Set by the coordinator before each provider call. */
	void SetCurrentProvider(const FString& Name, int32 Priority) { CurrentProviderName = Name; CurrentProviderPriority = Priority; }

private:
	FCustomNavDiagnostics& Diagnostics;
	TArray<FCustomNavGeometryChunk> Chunks;
	TMap<FCustomNavSourceKey, int32> ChunkIndexByKey;
	FString CurrentProviderName;
	int32 CurrentProviderPriority = 0;
	bool bHasConflict = false;
};
