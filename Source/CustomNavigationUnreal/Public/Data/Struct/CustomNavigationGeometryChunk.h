// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationSolidVolume.h"
#include "Data/Struct/CustomNavigationSourceKey.h"

/** One copied piece of geometry, owned by the collector. World space, centimeters. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavGeometryChunk
{
	FCustomNavSourceKey Key;
	/** Changes whenever this source's geometry changes. Equal key + equal revision means equal payload. */
	uint64 Revision = 0;
	TArray<FVector> Vertices;
	/** 3 per triangle, zero-based into Vertices. */
	TArray<int32> Indices;
	/** Empty = every triangle is a walkable candidate; otherwise one CustomNavigation::Area id per triangle. */
	TArray<uint8> TriangleAreas;
	/** Closed solids of this source whose inside must never become walkable (see FCustomNavSolidVolume). */
	TArray<FCustomNavSolidVolume> SolidVolumes;
	/** Priority of the provider that produced the chunk (used to resolve key conflicts). */
	int32 ProviderPriority = 0;
	/** Debug name of the provider that produced the chunk. */
	FString ProviderName;

	/** Bytes retained by this chunk, including allocated capacity in its nested arrays. */
	[[nodiscard]] SIZE_T GetRetainedSize() const;
};

/** A chunk whose owner promises not to change it any more, so any thread may read it. */
using FCustomNavGeometryChunkPtr = TSharedPtr<const FCustomNavGeometryChunk, ESPMode::ThreadSafe>;
