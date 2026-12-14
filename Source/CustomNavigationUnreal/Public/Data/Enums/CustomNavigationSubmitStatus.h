// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationSubmitStatus.generated.h"

/** Immediate answer of FCustomNavRuntime to a submission. Only Accepted comes with a handle. */
UENUM(BlueprintType)
enum class ECustomNavSubmitStatus : uint8
{
	/** Nothing was submitted. */
	None,
	/** The handle yields exactly one terminal result. */
	Accepted,
	/** A request, region or memory limit is reached. Collect results or wait for running work, then submit again. */
	QueueFull,
	/** The request is malformed, or it alone exceeds a limit, so it would be refused even by an idle runtime. */
	InvalidInput,
	/** An update names a region that does not exist in the given coordinate frame. */
	UnknownRegion,
	/** The runtime is shut down. */
	ShutDown
};
