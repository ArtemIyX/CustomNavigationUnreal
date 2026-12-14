// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationPathRequest.h"
#include "Data/Struct/CustomNavigationRegionMesh.h"

/** One path query taken by the query worker. The mesh is immutable, so the whole query sees one revision. */
struct FCustomNavPathJob
{
	uint64 Id = 0;
	FCustomNavPathRequest Request;
	/** Current mesh of the region when the query started; null when it had none. */
	FCustomNavRegionMeshPtr Mesh;
};
