// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Templates/UniquePtr.h"
#include "Navigation/CustomNavigationDetourTileDataDeleter.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Navigation/Internal/CustomNavigationDetourMesh.h"

class FCustomNavTileGrid;
struct FCustomNavTileAssemblyInput;
struct FCustomNavTileCandidate;
struct FCustomNavTileOutput;

/**
 * Builds the candidate navmesh of a tiled region publication on the game thread: a fresh Detour navmesh in the region's
 * shared frame with every non-empty tile installed in grid order, plus the tiles' debug geometry merged into one region
 * mesh. Each tile gets its own copy of the cached data, because Detour writes links into installed tile data.
 * All or nothing: when Detour rejects any tile, nothing is returned and the cache is untouched.
 */
class FCustomNavTileAssembler
{
public:
	/** Stage name for timings and diagnostics. */
	static const FName StageName;
	/** Timing key of the game-thread collection of the tiles baked for a publication. */
	static const FName CollectStageName;

	/** Returns the assembled mesh, or nullptr with a TileAssemblyFailed or AllocationFailed error. */
	[[nodiscard]] static FCustomNavRegionMeshPtr Assemble(
		const FCustomNavTileAssemblyInput& Input, FCustomNavDiagnostics& Diagnostics);

private:
	using FTileDataPtr = TUniquePtr<uint8, FCustomNavDetourTileDataDeleter>;
	using FMilliseconds = double;

	static constexpr FMilliseconds MillisecondsPerSecond = 1000.0;
	static constexpr int32 IndicesPerTriangle = 3;

	[[nodiscard]] static FCustomNavDetourMesh::FNavMeshPtr InitNavMesh(
		const FCustomNavTileGrid& Grid, FCustomNavDiagnostics& Diagnostics);
	/** Installs the tiles; returns the total installed data size, or INDEX_NONE when Detour rejected a tile. */
	[[nodiscard]] static int32 AddTiles(CustomNavRecast::dtNavMesh& NavMesh, const FCustomNavTileAssemblyInput& Input,
		FCustomNavDiagnostics& Diagnostics);
	[[nodiscard]] static bool AddTile(
		CustomNavRecast::dtNavMesh& NavMesh, const FCustomNavTileOutput& Tile, FCustomNavDiagnostics& Diagnostics);
	static void ReserveMesh(const FCustomNavTileAssemblyInput& Input, FCustomNavRegionMesh& Mesh);
	static void AppendDebugMesh(const FCustomNavRegionMesh& Source, FCustomNavRegionMesh& Target);
	static void AppendDetailMesh(const FCustomNavRegionMesh& Source, int32 PolyBase, FCustomNavRegionMesh& Target);
	static void AppendTileInfo(
		const FCustomNavTileCandidate& Candidate, const FCustomNavTileGrid& Grid, FCustomNavRegionMesh& Target);
	static void AppendTimings(const FCustomNavTileCandidate& Candidate, FCustomNavRegionMesh& Target);
};
