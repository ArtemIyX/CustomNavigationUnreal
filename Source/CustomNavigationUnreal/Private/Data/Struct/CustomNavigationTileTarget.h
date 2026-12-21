// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Runtime/CustomNavigationGeometryLease.h"

/** What one tile of a streaming region is: unloaded, or loaded with a generation and its input. */
struct FCustomNavTileTarget
{
	using FGeneration = uint64;

	/** The generation of every unloaded tile; loads get others. */
	static constexpr FGeneration UnloadedGeneration = 0;

	FGeneration Generation = UnloadedGeneration;
	uint64 InputRevision = 0;
	/** Input of a loaded tile, shared with the builder. */
	FCustomNavGeometryLeasePtr Geometry;

	[[nodiscard]] bool IsLoaded() const { return Generation != UnloadedGeneration; }
	[[nodiscard]] bool IsSameAs(const FCustomNavTileTarget& Other) const
	{
		return Generation == Other.Generation && Geometry == Other.Geometry;
	}
};
