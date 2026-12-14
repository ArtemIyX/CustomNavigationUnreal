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
	 * Checked when this completion is extracted. If its region was changed, removed or moved to another frame by that
	 * point, an old route becomes MeshUnavailable without a revision or waypoints. Other blocks in the same collection
	 * call may observe later revisions.
	 */
	FCustomNavPathResult Result;
};
