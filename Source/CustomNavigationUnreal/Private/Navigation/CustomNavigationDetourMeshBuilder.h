// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Templates/UniquePtr.h"
#include "Navigation/CustomNavigationDetourTileDataDeleter.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Navigation/Internal/CustomNavigationDetourMesh.h"

struct FCustomNavDetourMeshInput;

namespace CustomNavRecast
{
struct dtNavMeshCreateParams;
struct rcPolyMesh;
}

/** Creates the single Detour tile of a region build from its Recast polygon mesh. Runs on the build thread. */
class FCustomNavDetourMeshBuilder
{
public:
	/** Stage name for timings and diagnostics. */
	static const FName StageName;

	/**
	 * Builds the navmesh. Area ids are kept, and every polygon with a walkable area gets
	 * FCustomNavDetourMesh::WalkablePolyFlag. Returns nullptr and adds an error diagnostic when Detour rejects the mesh
	 * or runs out of memory; nothing stays allocated then.
	 */
	[[nodiscard]] static FCustomNavDetourMeshPtr Build(
		const FCustomNavDetourMeshInput& Input, FCustomNavDiagnostics& Diagnostics);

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
	[[nodiscard]] static FCustomNavDetourMeshPtr CreateNavMesh(
		FTileDataPtr&& TileData, int32 TileDataSize, const FVector& Origin, FCustomNavDiagnostics& Diagnostics);
};
