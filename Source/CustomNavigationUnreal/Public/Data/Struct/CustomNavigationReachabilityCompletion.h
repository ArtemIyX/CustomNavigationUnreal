// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationReachabilityResult.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"

/** Terminal result of one reachability submission. */
struct FCustomNavReachabilityCompletion
{
	FCustomNavRequestHandle Handle;
	/**
	 * Checked when this completion is extracted, like FCustomNavPathCompletion: a result whose region was changed,
	 * removed or moved to another frame by then becomes MeshUnavailable without a revision or polygons.
	 */
	FCustomNavReachabilityResult Result;
};
