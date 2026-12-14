// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/CustomNavigationTypes.h"

/** How the latest build of a runtime region ended. */
struct FCustomNavBuildOutcome
{
	ECustomNavBuildStatus Status = ECustomNavBuildStatus::None;
	FCustomNavDiagnostics Diagnostics;
	/** Published mesh; set only on Success. */
	FCustomNavRegionMeshPtr Mesh;
};
