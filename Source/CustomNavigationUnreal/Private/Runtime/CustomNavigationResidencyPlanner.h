// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Runtime/CustomNavigationGeometryLease.h"

class FCustomNavTileGrid;
struct FCustomNavResidencyChange;
struct FCustomNavTileResidencyRequest;
struct FCustomNavTileResidencyState;

/**
 * Plans a tile residency submission against a captured region without the runtime lock: the new tile and input maps,
 * the tiles to bake again and the resident tiles that would miss an input. The request must be validated against the
 * grid already.
 */
class FCustomNavResidencyPlanner
{
public:
	/** Every argument must outlive the planner. */
	FCustomNavResidencyPlanner(const FCustomNavTileGrid& InGrid, const FCustomNavTileResidencyState& InCurrent,
		const FCustomNavTileResidencyRequest& InRequest);

	/** @param Leases Geometry of Request.SetGeometry, one per entry and in the same order. */
	void Plan(const TArray<FCustomNavGeometryLeasePtr>& Leases, FCustomNavResidencyChange& OutChange) const;

private:
	void PlanInputs(const TArray<FCustomNavGeometryLeasePtr>& Leases, FCustomNavResidencyChange& Change,
		TArray<FIntPoint>& OutChangedCoords) const;
	void PlanTiles(FCustomNavResidencyChange& Change) const;
	void FindDirtyTiles(const TArray<FIntPoint>& ChangedCoords, FCustomNavResidencyChange& Change) const;
	void FindMissingInputs(FCustomNavResidencyChange& Change) const;
	void CheckTileInputs(const FIntPoint& Coord, FCustomNavResidencyChange& Change) const;

	const FCustomNavTileGrid& Grid;
	const FCustomNavTileResidencyState& Current;
	const FCustomNavTileResidencyRequest& Request;
};
