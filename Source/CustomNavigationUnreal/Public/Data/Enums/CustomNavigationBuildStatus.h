// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationBuildStatus.generated.h"

/** Final outcome of one build attempt. */
UENUM(BlueprintType)
enum class ECustomNavBuildStatus : uint8
{
	/** No build finished yet. */
	None,
	Success,
	/** Providers returned no usable triangles. */
	NoGeometry,
	/** Geometry was valid but nothing walkable remained after filtering. */
	NoWalkableSurface,
	/** Snapshot validation failed (bad indices, NaN, bad settings, too large...), or the voxelized input exceeds a Recast capacity limit. */
	InvalidInput,
	/** A provider failed or providers disagreed about a source. */
	CollectionFailed,
	/** A Recast stage failed. */
	BuildFailed,
	/** The build was cancelled cooperatively. */
	Cancelled,
	/** FCustomNavRuntime only: a later submission of the same region replaced this one before it finished. */
	Superseded,
	/**
	 * FCustomNavRuntime only: the loaded tile reads coordinates whose geometry is not declared. The tile stays loaded and
	 * is baked as soon as they are.
	 */
	MissingInput,
};
