// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/** What counts against the limits of FCustomNavRuntimeConfig at one moment. */
struct FCustomNavRuntimeStats
{
	/** Path queries without a collected result. */
	int32 NumPathRequests = 0;
	/** Waypoint memory reserved for or held by those queries [bytes]. */
	int64 PathResultBytes = 0;
	/** Region submissions without a collected result. */
	int32 NumBuildRequests = 0;
	/** Geometry held for unfinished builds [bytes]. */
	int64 GeometryBytes = 0;
	int32 NumRegions = 0;
};
