// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationBuildStatus.h"
#include "Data/Struct/CustomNavigationDiagnostics.h"
#include "Data/Struct/CustomNavigationRegionMesh.h"
#include "Data/Struct/CustomNavigationBuildToken.h"

/** Output of one build. Plain owned data. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavBuildResult
{
	FCustomNavBuildToken Token;
	ECustomNavBuildStatus Status = ECustomNavBuildStatus::None;
	FCustomNavDiagnostics Diagnostics;
	/** Set only when Status == Success. For a tile of a tiled region it carries no DetourMesh (see DetourTileData). */
	TSharedPtr<FCustomNavRegionMesh, ESPMode::ThreadSafe> Mesh;
	/** Serialized Detour tile of a tiled region's tile build; set only when Status == Success. */
	TArray<uint8> DetourTileData;
	double TotalBuildMs = 0.0;
};
