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
	/** The update's captured region was replaced, or its key and frame do not identify a region. */
	UnknownRegion,
	/** The runtime is shut down. */
	ShutDown,
	/** Another update changed the region revision. Rebase the geometry and dirty bounds before retrying. */
	StaleRevision,
	/**
	 * A tile residency request would leave a resident tile without the input of a coordinate it reads. The diagnostics
	 * name the tile and the coordinate. Supply that geometry (an empty array if it holds nothing) or unload the tile.
	 */
	MissingInput
};
