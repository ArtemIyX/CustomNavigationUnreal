// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationPathResult.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"

/** Terminal result of one path submission. */
struct FCustomNavPathCompletion
{
	FCustomNavRequestHandle Handle;
	/**
	 * Checked again at collection: when the region was changed, removed or moved to another frame after the query ran, the
	 * result is MeshUnavailable without a revision and without waypoints.
	 */
	FCustomNavPathResult Result;
};
