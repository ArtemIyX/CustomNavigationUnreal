// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Build/CustomNavigationTiledRegion.h"
#include "Data/Enums/CustomNavigationRegionMode.h"
#include "Data/Struct/CustomNavigationBuilderTile.h"
#include "Data/Struct/CustomNavigationBuildToken.h"
#include "Runtime/CustomNavigationChunkBoundsCache.h"

struct FCustomNavBuildOutcome;
struct FCustomNavBuildTurn;
struct FCustomNavCancellation;
struct FCustomNavDiagnostics;
struct FCustomNavGeometryChunk;
struct FCustomNavTileContribution;
struct FCustomNavTileTarget;

/**
 * Tiles of one runtime region: what is dirty, baked and published. Used by the builder thread only, so baking and
 * assembling need no lock. It survives from build to build, which lets an update rebake only the tiles it touches.
 *
 * A streaming region keeps the loaded tiles, with their own geometry unless they read the declared geometry of the turn.
 * A tile change makes the tile dirty, an unload drops it, and every publication holds exactly the loaded tiles.
 */
class FCustomNavRegionBuild
{
public:
	using FRevision = FCustomNavTiledRegion::FRevision;

	/** Applies what was submitted since the last turn. Tiles it touches lose their unpublished results. */
	[[nodiscard]] bool Absorb(const FCustomNavBuildTurn& Turn);
	/** The tile to bake next; false when every dirty tile has a result and the region can be published. */
	[[nodiscard]] bool FindNextTile(FIntPoint& OutCoord) const;
	/**
	 * Starts the result of a tile with everything the bake is for: the tile's load and revision, and every coordinate it
	 * reads with its revision, all as of the turn.
	 */
	[[nodiscard]] TSharedRef<FCustomNavTileOutput, ESPMode::ThreadSafe> FreezeTile(
		const FCustomNavBuildTurn& Turn, const FIntPoint& Coord) const;
	[[nodiscard]] static FCustomNavBuildToken MakeToken(
		const FCustomNavBuildTurn& Turn, const FCustomNavTileOutput& Output);
	/** Bakes a frozen tile from the geometry of the turn. The result carries the status; it is not staged yet. */
	void BakeTile(const FCustomNavBuildTurn& Turn, const FCustomNavCancellation& Cancellation,
		FCustomNavTileOutput& Output) const;
	/** Keeps the result of a finished tile for the next publication. */
	[[nodiscard]] bool TryStage(const FCustomNavTileOutputPtr& Output);
	/**
	 * Caller-driven and streaming regions: marks every tile dirty again whose result was baked for another load or
	 * revision or from other input, so it is baked before the region is assembled. Returns true when it marked any.
	 */
	[[nodiscard]] bool RedirtyStaleTiles(const FCustomNavBuildTurn& Turn);
	/** Puts the whole region together from new and cached tiles. Changes nothing until Commit. */
	[[nodiscard]] FCustomNavBuildOutcome Assemble(const FCustomNavBuildTurn& Turn) const;
	/** Caller-driven and streaming regions: the tiles Assemble puts together, in grid order. Empty for other regions. */
	[[nodiscard]] TArray<FCustomNavTileOutputPtr> GetAssembledTiles(const FCustomNavBuildTurn& Turn) const;
	/** The assembled outcome was published: its new tiles become the cache. */
	void Commit(FRevision Revision);
	/** The build failed: its new tiles are dropped and stay dirty, so the next submission bakes them again. */
	void Discard();
	/** Bytes of the baked tile data kept for later publications. */
	[[nodiscard]] int64 GetCacheBytes() const;
	/** Reports that the tile reads a coordinate whose geometry nobody declared. */
	static void AddMissingInput(
		const FIntPoint& Coord, const FIntPoint& MissingCoord, FCustomNavDiagnostics& Diagnostics);

private:
	using FTileSources = TArray<const FCustomNavGeometryChunk*>;

	// Caller-driven regions, CustomNavigationRegionBuildResidency.cpp
	void AbsorbResidency(const FCustomNavBuildTurn& Turn);
	/** Fills in the generation of the resident tile and every coordinate its clip bounds reach, in grid order. */
	void FreezeResidentTile(const FCustomNavBuildTurn& Turn, FCustomNavTileOutput& Output) const;
	/**
	 * Geometry the resident tile of Output reads: the chunks of its contributors. Returns false, with a failed Output, when
	 * an input is missing.
	 */
	[[nodiscard]] bool FindResidentSources(
		const FCustomNavBuildTurn& Turn, FTileSources& OutSources, FCustomNavTileOutput& Output) const;
	[[nodiscard]] TArray<FIntPoint> GetResidentTiles() const;
	[[nodiscard]] bool IsResidentOutputCurrent(
		const FCustomNavBuildTurn& Turn, const FCustomNavTileOutput& Output) const;
	[[nodiscard]] FCustomNavBuildOutcome AssembleResident(const FCustomNavBuildTurn& Turn) const;

	// Declared geometry of streaming regions, CustomNavigationRegionBuildRegistry.cpp
	/** Fills in the coordinates whose declared geometry the tile depends on. */
	void FreezeRegistryTile(const FCustomNavBuildTurn& Turn, FCustomNavTileOutput& Output) const;
	/**
	 * Declared geometry of the contributors that reaches the tile of Output, in grid order. Returns false, with a failed
	 * Output, when an input is missing.
	 */
	[[nodiscard]] bool FindRegistrySources(
		const FCustomNavBuildTurn& Turn, FTileSources& OutSources, FCustomNavTileOutput& Output) const;
	/** Adds the chunks of the contribution that reach the tile of Coord and are not known yet. */
	void AppendSources(const FCustomNavTileContribution& Contribution, const FIntPoint& Coord,
		TSet<const FCustomNavGeometryChunk*>& InOutKnownChunks, FTileSources& InOutSources) const;

	/** Fills in the load and revision of the streaming tile, and what it reads. */
	void FreezeStreamingTile(const FCustomNavBuildTurn& Turn, FCustomNavTileOutput& Output) const;
	[[nodiscard]] bool IsStreamingOutputCurrent(
		const FCustomNavBuildTurn& Turn, const FCustomNavTileOutput& Output) const;
	/** The output was baked for the tile's current load and revision and from its current input, as of the turn. */
	[[nodiscard]] bool IsOutputCurrent(const FCustomNavBuildTurn& Turn, const FCustomNavTileOutput& Output) const;
	/** Tiles of the turn's region have a load of their own: it is caller-driven or streaming. */
	[[nodiscard]] static bool HasTileIdentity(const FCustomNavBuildTurn& Turn);
	/** Latest revision among the contributors. */
	[[nodiscard]] static FRevision GetLatestInput(const TArray<FCustomNavTileContributor>& Contributors);

	/** Geometry the tile of Output reads. Returns false, with a failed Output, when it cannot be found. */
	[[nodiscard]] bool FindSources(const FCustomNavBuildTurn& Turn, const FCustomNavCancellation& Cancellation,
		FTileSources& OutSources, FCustomNavTileOutput& Output) const;
	void BakeSources(const FCustomNavBuildTurn& Turn, const FTileSources& Sources,
		const FCustomNavCancellation& Cancellation, FCustomNavTileOutput& Output) const;
	void Reset(const FCustomNavBuildTurn& Turn);
	/** Applies the tile changes of a streaming region and indexes the geometry of tiles with new input. */
	[[nodiscard]] bool AbsorbTiles(const FCustomNavBuildTurn& Turn);
	void ApplyTile(const FIntPoint& Coord, const FCustomNavTileTarget& Target, FRevision Revision);
	[[nodiscard]] bool IndexTiles(const FCustomNavCancellation& Cancellation);
	/** Streaming regions: finds the tile's own or the declared geometry. */
	[[nodiscard]] bool FindStreamingSources(const FCustomNavBuildTurn& Turn, const FCustomNavCancellation& Cancellation,
		FTileSources& OutSources, FCustomNavTileOutput& Output) const;

	FCustomNavTiledRegion Tiles;
	FCustomNavChunkBoundsCache ChunkBounds;
	/** Caller-driven regions: generation of every resident tile. */
	TMap<FIntPoint, FRevision> Generations;
	ECustomNavRegionMode Mode = ECustomNavRegionMode::Full;
	/** Streaming regions only. */
	TMap<FIntPoint, FCustomNavBuilderTile> LoadedTiles;
};

using FCustomNavRegionBuildPtr = TSharedPtr<FCustomNavRegionBuild, ESPMode::ThreadSafe>;
