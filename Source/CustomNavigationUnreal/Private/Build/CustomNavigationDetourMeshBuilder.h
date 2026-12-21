// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Templates/UniquePtr.h"
#include "Data/Struct/CustomNavigationDetourTileDataDeleter.h"
#include "Data/CustomNavigationTypes.h"
#include "Query/CustomNavigationDetourMesh.h"

struct FCustomNavDetourMeshInput;

namespace CustomNavRecast
{
struct dtNavMeshCreateParams;
struct rcPolyMesh;
}

/**
 * Creates Detour data from a Recast polygon mesh on the build thread: the single-tile navmesh of a region build, or the
 * serialized tile of a tiled region, which the game thread later installs into the region's navmesh.
 */
class FCustomNavDetourMeshBuilder
{
public:
	/** Stage name for timings and diagnostics. */
	static const FName StageName;
	/** Every tile of a region is the only one at its coordinate. */
	static constexpr int32 TileLayer = 0;

	/**
	 * Builds the navmesh. Area ids are kept, and every polygon with a walkable area gets
	 * FCustomNavDetourMesh::WalkablePolyFlag. Returns nullptr and adds an error diagnostic when Detour rejects the mesh
	 * or runs out of memory; nothing stays allocated then.
	 */
	[[nodiscard]] static FCustomNavDetourMeshPtr Build(
		const FCustomNavDetourMeshInput& Input, FCustomNavDiagnostics& Diagnostics);

	/**
	 * Serializes one tile of a tiled region (Input.Tile is required). The tile keeps the border portal flags of the
	 * polygon mesh so Detour links it to its neighbours, and takes the exact core bounds as its bounds. Returns false
	 * and adds an error diagnostic when the tile has too many polygons or Detour rejects it.
	 */
	[[nodiscard]] static bool BuildTileData(
		const FCustomNavDetourMeshInput& Input, TArray<uint8>& OutData, FCustomNavDiagnostics& Diagnostics);

private:
	using FPolyFlags = FCustomNavDetourMesh::FPolyFlags;

	/** Polygons without a walkable area get no flags, so no query filter accepts them. */
	static constexpr FPolyFlags NoPolyFlags = 0;

	using FTileDataPtr = TUniquePtr<uint8, FCustomNavDetourTileDataDeleter>;

	[[nodiscard]] static TArray<FPolyFlags> MakePolyFlags(const CustomNavRecast::rcPolyMesh& PolyMesh);
	static void FillCreateParams(const FCustomNavDetourMeshInput& Input, const TArray<FPolyFlags>& PolyFlags,
		CustomNavRecast::dtNavMeshCreateParams& OutParams);
	static void FillDetailParams(
		const FCustomNavDetourMeshInput& Input, CustomNavRecast::dtNavMeshCreateParams& OutParams);
	static void FillTileParams(
		const FCustomNavDetourMeshInput& Input, CustomNavRecast::dtNavMeshCreateParams& OutParams);
	/** Checks the polygon count against MaxPolys and adds an OutputTooLarge error when it is exceeded. */
	[[nodiscard]] static bool CheckPolyCount(
		const CustomNavRecast::rcPolyMesh& PolyMesh, int32 MaxPolys, FCustomNavDiagnostics& Diagnostics);
	[[nodiscard]] static bool CreateTileData(CustomNavRecast::dtNavMeshCreateParams& Params, FTileDataPtr& OutTileData,
		int32& OutTileDataSize, FCustomNavDiagnostics& Diagnostics);
	[[nodiscard]] static FCustomNavDetourMeshPtr CreateNavMesh(
		FTileDataPtr&& TileData, int32 TileDataSize, const FVector& Origin, FCustomNavDiagnostics& Diagnostics);
};
