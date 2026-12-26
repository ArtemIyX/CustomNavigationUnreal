// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/** Whether a baked tile or an assembled region still is what the runtime region wants, or the first reason why not. */
enum class ECustomNavPublicationVerdict : uint8
{
	Current,
	/** The region was removed, or works on another build or revision. */
	OtherBuild,
	/** The region was submitted again: bounds, settings or coordinate frame may differ. */
	OtherGrid,
	/** A tile was unloaded, and possibly loaded again. */
	OtherGeneration,
	/** A tile was given other input of its own. */
	OtherTileRevision,
	/** A coordinate a tile read was changed, or new geometry reaches the tile. */
	OtherInput,
	/** The region has other tiles than the ones assembled. */
	OtherTileSet,
};
