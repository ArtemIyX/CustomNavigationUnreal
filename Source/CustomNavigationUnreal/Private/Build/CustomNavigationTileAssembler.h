// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Templates/UniquePtr.h"
#include "Data/Struct/CustomNavigationDetourTileDataDeleter.h"
#include "Data/CustomNavigationTypes.h"
#include "Query/CustomNavigationDetourMesh.h"

class FCustomNavTileGrid;
struct FCustomNavCancellation;
struct FCustomNavTileAssemblyInput;
struct FCustomNavTileCandidate;
struct FCustomNavTileOutput;

/**
 * Builds the candidate navmesh of a tiled region publication on the thread that owns the region: a fresh Detour navmesh
 * in the region's shared frame with every non-empty tile installed in grid order, plus the tiles' debug geometry merged
 * into one region mesh. Each tile gets its own copy of the cached data, because Detour writes links into installed tile
 * data.
 * All or nothing: when Detour rejects any tile, nothing is returned and the cache is untouched.
 */
class FCustomNavTileAssembler
{
public:
	/** Stage name for timings and diagnostics. */
	static const FName StageName;
	/** Timing key of the input collection of the tiles baked for a publication. */
	static const FName CollectStageName;

	/** Returns the assembled mesh, or nullptr on failure or cancellation. */
	[[nodiscard]] static FCustomNavRegionMeshPtr Assemble(
		const FCustomNavTileAssemblyInput& Input, FCustomNavDiagnostics& Diagnostics,
		const FCustomNavCancellation* Cancellation = nullptr);

private:
	using FTileDataPtr = TUniquePtr<uint8, FCustomNavDetourTileDataDeleter>;
	using FMilliseconds = double;

	static constexpr FMilliseconds MillisecondsPerSecond = 1000.0;
	static constexpr int32 IndicesPerTriangle = 3;

	[[nodiscard]] static FCustomNavDetourMesh::FNavMeshPtr InitNavMesh(
		const FCustomNavTileGrid& Grid, FCustomNavDiagnostics& Diagnostics);
	[[nodiscard]] static bool AddTiles(CustomNavRecast::dtNavMesh& NavMesh,
		TConstArrayView<FCustomNavTileCandidate> Tiles, FCustomNavDiagnostics& Diagnostics,
		const FCustomNavCancellation* Cancellation);
	[[nodiscard]] static bool AddTile(
		CustomNavRecast::dtNavMesh& NavMesh, const FCustomNavTileOutput& Tile, FCustomNavDiagnostics& Diagnostics);
	/** Detour places a tile by its header, so data baked for another coordinate or layer must never be installed. */
	[[nodiscard]] static bool ValidateHeader(const FCustomNavTileOutput& Tile, FCustomNavDiagnostics& Diagnostics);
	static void ReserveMesh(const FCustomNavTileAssemblyInput& Input, FCustomNavRegionMesh& Mesh);
	[[nodiscard]] static bool IsCancelled(const FCustomNavCancellation* Cancellation);
	[[nodiscard]] static bool AppendDebugMesh(const FCustomNavRegionMesh& Source, FCustomNavRegionMesh& Target,
		const FCustomNavCancellation* Cancellation);
	[[nodiscard]] static bool AppendDetailMesh(const FCustomNavRegionMesh& Source, int32 PolyBase,
		FCustomNavRegionMesh& Target, const FCustomNavCancellation* Cancellation);
	static void AppendTileInfo(
		const FCustomNavTileCandidate& Candidate, const FCustomNavTileGrid& Grid, FCustomNavRegionMesh& Target);
	static void AppendTimings(const FCustomNavTileCandidate& Candidate, FCustomNavRegionMesh& Target);
};
