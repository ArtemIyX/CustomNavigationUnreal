// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationTileInputSource.h"
#include "Runtime/CustomNavigationGeometryLease.h"

/** What one tile of a streaming region is: unloaded, or loaded with a generation and its input. */
struct FCustomNavTileTarget
{
	using FGeneration = uint64;

	/** The generation of every unloaded tile; loads get others. */
	static constexpr FGeneration UnloadedGeneration = 0;

	FGeneration Generation = UnloadedGeneration;
	/** The caller's version of Geometry, or the latest registry change that concerns a tile that reads the registry. */
	uint64 InputRevision = 0;
	/**
	 * The runtime's own number of the change that set this target. InputRevision is the caller's and may return to an
	 * earlier value with other geometry; this one never repeats.
	 */
	uint64 DesiredRevision = 0;
	ECustomNavTileInputSource Source = ECustomNavTileInputSource::Request;
	/** Own input of a loaded tile, shared with the builder; null for a tile that reads the registry. */
	FCustomNavGeometryLeasePtr Geometry;

	[[nodiscard]] bool IsLoaded() const { return Generation != UnloadedGeneration; }
	[[nodiscard]] bool IsReadingRegistry() const { return IsLoaded() && Source == ECustomNavTileInputSource::Registry; }
	/** Asked for the same by the caller. Registry changes in between do not count: they are not the tile's own. */
	[[nodiscard]] bool IsSameAs(const FCustomNavTileTarget& Other) const
	{
		return Generation == Other.Generation && Source == Other.Source && Geometry == Other.Geometry;
	}
};
