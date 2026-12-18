// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationProjectionRequest.h"

/** Input of FCustomNavRuntime::SubmitProjection. */
struct FCustomNavProjectionSubmission
{
	FCustomNavProjectionRequest Request;
	/** Frame of the point. A region in another frame is MeshUnavailable for this query. */
	uint64 CoordinateFrame = 0;
};
