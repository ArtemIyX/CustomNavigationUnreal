// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationPathStatus.h"

/** Output of a path query: UCustomNavigationWorldSubsystem::FindPath or FCustomNavRuntime::CollectPaths. */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavPathResult
{
	ECustomNavPathStatus Status = ECustomNavPathStatus::None;
	/** Revision of the navmesh the query ran on; 0 when no navmesh was used (InvalidInput, MeshUnavailable, Cancelled). */
	uint64 Revision = 0;
	/**
	 * World-space route [cm] from the projected start to the projected goal (Complete) or to the reachable point
	 * closest to it (Partial). Empty for every other status.
	 */
	TArray<FVector> Waypoints;

	/** True when Waypoints holds a route. */
	[[nodiscard]] bool HasRoute() const
	{
		return Status == ECustomNavPathStatus::Complete || Status == ECustomNavPathStatus::Partial;
	}
};
