// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationBuildStatus.h"
#include "Data/Struct/CustomNavigationDiagnostics.h"
#include "Data/Struct/CustomNavigationRegionKey.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"

/**
 * Terminal result of one region submission. Holds no mesh, so results that are never collected stay small; a successful
 * build is published already, see FCustomNavRuntime::GetCurrentMesh.
 */
struct FCustomNavBuildCompletion
{
	FCustomNavRequestHandle Handle;
	FCustomNavRegionKey Key;
	/**
	 * Success, NoGeometry or NoWalkableSurface for a finished build, Superseded when a later submission of the region took
	 * over, Cancelled after a cancel, a removal or a shutdown, otherwise a failure.
	 */
	ECustomNavBuildStatus Status = ECustomNavBuildStatus::None;
	/** Revision the submission was built for; a published mesh and the paths found on it carry the same one. */
	uint64 Revision = 0;
	FCustomNavDiagnostics Diagnostics;
	/** At collection, this region instance and revision are still current. No-op updates share the existing revision. */
	uint8 bIsCurrent : 1 = 0;
};
