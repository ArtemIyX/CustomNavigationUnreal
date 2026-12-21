// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationDiagnosticCode.generated.h"

/** Machine-readable diagnostic codes. Tests assert on these. */
UENUM(BlueprintType)
enum class ECustomNavDiagnosticCode : uint8
{
	None,
	// Collection
	ProviderFailed,
	SourceConflict,
	DuplicateSourceSkipped,
	RegistryChangedDuringCollection,
	ChunkInvalid,
	// Validation
	InvalidBounds,
	InvalidSettings,
	NoGeometry,
	NonFiniteVertex,
	BadIndexCount,
	IndexOutOfRange,
	DegenerateTriangleDropped,
	BadAreaCount,
	InvalidAreaId,
	GridTooLarge,
	TooManyVertices,
	TooManyTriangles,
	// Build
	AllocationFailed,
	RecastStageFailed,
	RecastLog,
	NoWalkableSurface,
	Cancelled,
	/** The voxelized input exceeds a Recast capacity limit: walkable spans, spans per column or watershed regions. */
	OutputTooLarge,
	// Scheduling and dynamic correctness (appended to keep existing values stable)
	/** A provider cannot report its geometry changes, so the mesh may go out of date without notice. */
	ProviderChangesNotReported,
	/** The region kept changing for longer than MaxLatencySeconds; an older but finished build was published as stale. */
	PublishedUnderChurn,
	/** A solid volume has fewer than 3 footprint points, a non-finite value or MaxZ below MinZ. */
	InvalidSolidVolume,
	/** A registered source has no usable collision (no mesh, no body setup, or none of the requested kind). */
	CollisionUnavailable,
	/** A source has collision elements of a kind the provider cannot convert (tapered capsules, level sets). */
	UnsupportedCollision,
	/** Detour rejected the polygon mesh or could not create the navmesh tile from it. */
	DetourBuildFailed,
	/** Tiled build: the region is not a whole number of tiles, or the tile size, tile count or extent is out of range. */
	InvalidTileGrid,
	/** Tiled build: one tile failed, so the whole batch was discarded and the last published mesh kept. */
	TileBuildFailed,
	/** Tiled build: Detour rejected a tile while the candidate navmesh was assembled. */
	TileAssemblyFailed,
	/** Tiled build: a tile ran out of links to its neighbours, so some crossings are missing from the published mesh. */
	TileLinksMissing,
	// Asynchronous runtime
	/** FCustomNavRuntime: the submission is incomplete: no region id, a null geometry chunk or no finite dirty bounds. */
	InvalidSubmission,
	/** FCustomNavRuntime: the submission alone needs more memory than the runtime may hold. */
	SubmissionTooLarge,
	// Tile residency
	/** FCustomNavRuntime: a tile request names a coordinate outside the region grid. */
	InvalidTileCoordinate,
	/** FCustomNavRuntime: a resident tile would read a coordinate that has no input geometry. */
	TileInputMissing,
	/**
	 * FCustomNavRuntime: a tile request names a region that is not streaming or a tile outside its grid, or loads a loaded
	 * tile with other input; or SubmitUpdate names a streaming region.
	 */
	InvalidTileRequest,
};
