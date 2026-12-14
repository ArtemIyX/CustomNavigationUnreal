// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationPathRequest.h"

/** Input of FCustomNavRuntime::SubmitPath. */
struct FCustomNavPathSubmission
{
	FCustomNavPathRequest Request;
	/** Frame of the endpoints. A region in another frame is MeshUnavailable for this query. */
	uint64 CoordinateFrame = 0;
};
