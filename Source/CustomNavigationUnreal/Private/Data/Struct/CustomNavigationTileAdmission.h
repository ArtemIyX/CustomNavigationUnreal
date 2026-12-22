// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationTileInputSource.h"
#include "Data/Enums/CustomNavigationTileRequestKind.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"
#include "Data/Struct/CustomNavigationTileKey.h"

/** A tile request of any kind, as admission of FCustomNavRuntimeState handles it during one submission call. */
struct FCustomNavTileAdmission
{
	ECustomNavTileRequestKind Kind = ECustomNavTileRequestKind::Load;
	FCustomNavTileKey Key;
	/** Update and unload. */
	uint64 ExpectedGeneration = 0;
	/** Load and update. */
	ECustomNavTileInputSource Source = ECustomNavTileInputSource::Request;
	uint64 InputRevision = 0;
	/** Load and update: the caller's geometry, valid for the duration of the submission call. Null for an unload. */
	const TArray<FCustomNavGeometryChunkPtr>* Geometry = nullptr;
};
