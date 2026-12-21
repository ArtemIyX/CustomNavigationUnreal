// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/** What an accepted tile request does to its tile. */
enum class ECustomNavTileTransition : uint8
{
	/** Replaces what the tile is asked to be; earlier unfinished requests of the tile end as Superseded. */
	Change,
	/** A duplicate of what the tile is asked to be: waits for the build that publishes it. */
	Join,
	/** A duplicate of what the last build of the region failed to publish: waits and builds the region again. */
	Retry,
	/** Changes nothing that is not published already: finishes at once. */
	Complete
};
