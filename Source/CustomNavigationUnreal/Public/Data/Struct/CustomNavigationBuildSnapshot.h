// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationBuildSettings.h"
#include "Data/Struct/CustomNavigationBuildToken.h"
#include "Data/Struct/CustomNavigationSnapshotTile.h"
#include "Data/Struct/CustomNavigationSnapshotVolume.h"
#include "Data/Struct/CustomNavigationSourceKey.h"

/**
 * Frozen input of one Recast build. Owns all data by value, no UObjects, no pointers to live data.
 * Shared to the worker as TSharedRef<const FCustomNavBuildSnapshot, ESPMode::ThreadSafe>.
 *
 * Coordinates: "Recast local" space.
 *   1. Origin (double, UE world) = centre of the region is subtracted in double precision (tiles share it).
 *   2. Axes are swapped: Recast (x, y, z) = UE local (X, Z, Y). Recast Y is up.
 *   3. Because the swap mirrors the space, every triangle (A, B, C) is stored as (A, C, B) so a UE
 *      upward face (+Z normal, right-hand rule) becomes a Recast upward face (+Y normal).
 * Units stay centimeters.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavBuildSnapshot
{
	FCustomNavBuildToken Token;
	FCustomNavBuildSettings Settings;

	FVector WorldOrigin = FVector::ZeroVector;
	/** Footprint of the output: the region, or a tile's core bounds. */
	FBox WorldBounds = FBox(ForceInit);
	/** Voxel grid in Recast local space; for a tile it includes the border. */
	FVector3f RecastBoundsMin = FVector3f::ZeroVector;
	FVector3f RecastBoundsMax = FVector3f::ZeroVector;
	/** Set for a tiled build (Token.IsTile()). */
	FCustomNavSnapshotTile Tile;

	/** x,y,z triples in Recast local space. */
	TArray<float> Vertices;
	/** 3 per triangle, already re-wound for Recast. */
	TArray<int32> Indices;
	/** One area id per triangle (always filled; defaults to CustomNavigation::Area::Walkable). */
	TArray<uint8> TriangleAreas;

	/** Closed solids; walkable spans inside them are removed (solid tops before erosion, the others after it). */
	TArray<FCustomNavSnapshotVolume> SolidVolumes;

	/** Source keys and revisions that went into this snapshot (diagnostics only). */
	TArray<TPair<FCustomNavSourceKey, uint64>> Sources;

	int32 NumVertices() const { return Vertices.Num() / 3; }
	int32 NumTriangles() const { return Indices.Num() / 3; }
	/** Bytes retained by this snapshot, including allocated capacity in its nested arrays. */
	[[nodiscard]] SIZE_T GetRetainedSize() const;
};

using FCustomNavBuildSnapshotRef = TSharedRef<const FCustomNavBuildSnapshot, ESPMode::ThreadSafe>;
