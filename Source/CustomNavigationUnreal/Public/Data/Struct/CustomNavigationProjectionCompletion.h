// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationProjectionResult.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"

/** Terminal result of one projection submission. */
struct FCustomNavProjectionCompletion
{
	FCustomNavRequestHandle Handle;
	/**
	 * Checked when this completion is extracted, like FCustomNavPathCompletion: a result whose region was changed,
	 * removed or moved to another frame by then becomes MeshUnavailable without a revision, location or polygon.
	 */
	FCustomNavProjectionResult Result;
};
