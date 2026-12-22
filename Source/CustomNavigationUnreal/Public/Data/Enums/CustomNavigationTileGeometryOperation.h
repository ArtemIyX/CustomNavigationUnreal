// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationTileGeometryOperation.generated.h"

/** What FCustomNavRuntime::SubmitTileGeometry does to the input geometry of a tile coordinate. */
UENUM(BlueprintType)
enum class ECustomNavTileGeometryOperation : uint8
{
	/** Replaces everything the coordinate contributes; it becomes Available. */
	SetGeometry,
	/** Declares that the coordinate has no geometry; it becomes ExplicitlyEmpty. */
	DeclareEmpty,
	/** Takes the declaration back; the coordinate becomes Missing and tiles that read it leave the navmesh. */
	Withdraw
};
