// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationRaycastResult.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"

/** Terminal result of one raycast submission. */
struct FCustomNavRaycastCompletion
{
	FCustomNavRequestHandle Handle;
	/**
	 * Checked when this completion is extracted, like FCustomNavPathCompletion: a result whose region was changed,
	 * removed or moved to another frame by then becomes MeshUnavailable without a revision or hit.
	 */
	FCustomNavRaycastResult Result;
};
