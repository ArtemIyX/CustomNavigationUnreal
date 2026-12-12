// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationRegionState.generated.h"

/** Scheduling state of one region (independent from the last outcome). */
UENUM(BlueprintType)
enum class ECustomNavRegionState : uint8
{
	Idle,
	/** A build is wanted and waits for the worker slot. */
	Pending,
	Building,
	/** The published mesh matches the desired revision. */
	Ready,
	/** The last build of the desired revision failed. */
	Failed,
	/**
	 * A build is wanted, but the pending queue is full (FCustomNavSchedulingPolicy::MaxPendingRegions).
	 * The region keeps its place in a FIFO overflow list and moves to Pending when room frees; the change is not lost.
	 */
	Deferred,
};
