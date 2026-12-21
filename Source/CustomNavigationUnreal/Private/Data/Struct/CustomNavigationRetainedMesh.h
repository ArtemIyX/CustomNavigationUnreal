// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

struct FCustomNavRegionMesh;

/** A mesh that stopped being current. It counts against the retained limit while a reader still holds it. */
struct FCustomNavRetainedMesh
{
	TWeakPtr<const FCustomNavRegionMesh, ESPMode::ThreadSafe> Mesh;
	int64 Bytes = 0;
};
