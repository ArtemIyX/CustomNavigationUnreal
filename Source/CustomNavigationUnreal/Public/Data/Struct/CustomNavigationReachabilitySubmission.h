// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationReachabilityRequest.h"

/** Input of FCustomNavRuntime::SubmitReachability. */
struct FCustomNavReachabilitySubmission
{
	FCustomNavReachabilityRequest Request;
	/** Frame of the start. A region in another frame is MeshUnavailable for this query. */
	uint64 CoordinateFrame = 0;
};
