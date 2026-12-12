// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationStaticMeshGeometry.h"

/** The part of a component's geometry one region keeps (FCustomNavChunkCropper). */
struct FCustomNavCroppedChunk
{
	FCustomNavStaticMeshGeometry Geometry;
	/** One per kept triangle; empty when the source had none. */
	TArray<uint8> Areas;
};
