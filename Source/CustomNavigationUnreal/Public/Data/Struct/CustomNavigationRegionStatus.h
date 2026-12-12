// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationBuildStatus.h"
#include "Data/Enums/CustomNavigationRegionState.h"
#include "Data/Struct/CustomNavigationDiagnostics.h"
#include "Data/Struct/CustomNavigationRegionKey.h"

/** Status snapshot of one region, returned by value from the subsystem. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavRegionStatus
{
	FCustomNavRegionKey Key;
	ECustomNavRegionState State = ECustomNavRegionState::Idle;
	/** Outcome of the last finished (non-discarded) build. */
	ECustomNavBuildStatus LastOutcome = ECustomNavBuildStatus::None;
	uint64 DesiredRevision = 0;
	/** Revision of the published mesh, 0 if none. */
	uint64 PublishedRevision = 0;
	/** True if a published mesh exists but is older than DesiredRevision (geometry changed or last build failed). */
	bool bPublishedIsStale = false;
	/** Diagnostics of the last finished build attempt (collection, validation or Recast). */
	FCustomNavDiagnostics LastDiagnostics;
	/** Number of completions dropped because they were obsolete. */
	int32 DiscardedCompletions = 0;
	/**
	 * True if the published mesh was collected while a provider that cannot report changes was registered
	 * (ICustomNavGeometryProvider::ReportsGeometryChanges() == false). Such a mesh is not guaranteed to follow
	 * runtime geometry changes: treat it as correct only for static geometry.
	 */
	bool bDynamicCorrectnessUnsupported = false;
	/** Tiled builds: tiles whose input changed since the last publication and that wait to be rebaked, in grid order. */
	TArray<FIntPoint> DirtyTiles;
	/** Tiled builds: tiles baked by Recast for this region so far, published or not. */
	int32 TilesBaked = 0;
	/** Tiled builds: bytes of tile data and tile debug geometry kept for reuse, in addition to the published mesh. */
	int64 TileCacheBytes = 0;
};
