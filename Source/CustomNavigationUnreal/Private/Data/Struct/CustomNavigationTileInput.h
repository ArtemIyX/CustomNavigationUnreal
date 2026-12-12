// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

struct FCustomNavBuildSnapshot;
struct FCustomNavTileOutput;

/** One tile whose geometry is collected and validated, but not baked yet. */
struct FCustomNavTileInput
{
	/** What the worker bakes. Has no triangles when Output's status is NoGeometry. */
	TSharedPtr<FCustomNavBuildSnapshot, ESPMode::ThreadSafe> Snapshot;
	/** The tile's result with the collection part filled in: Success or NoGeometry is the snapshot's status. */
	TSharedPtr<FCustomNavTileOutput, ESPMode::ThreadSafe> Output;
};
