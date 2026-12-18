// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationQueryRequest.h"
#include "Data/Struct/CustomNavigationRegionMesh.h"

/** One query taken by a query worker. The mesh is immutable, so the whole query sees one revision. */
struct FCustomNavQueryJob
{
	uint64 Id = 0;
	FCustomNavQueryRequest Request;
	/** Current mesh of the region when the query started; null when it had none. */
	FCustomNavRegionMeshPtr Mesh;
};
