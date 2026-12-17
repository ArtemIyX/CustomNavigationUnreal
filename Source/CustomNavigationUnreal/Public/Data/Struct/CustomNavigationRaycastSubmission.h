// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationRaycastRequest.h"

/** Input of FCustomNavRuntime::SubmitRaycast. */
struct FCustomNavRaycastSubmission
{
	FCustomNavRaycastRequest Request;
	/** Frame of the points. A region in another frame is MeshUnavailable for this query. */
	uint64 CoordinateFrame = 0;
};
