// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

class FCustomNavTileTestEnv;

/**
 * A box that moves back and forth along the X seam of the region around Center, through the corner of its four tiles.
 * It and a floor below it are the only geometry of Env's provider. Env must outlive the obstacle.
 */
class FCustomNavTileMovingObstacle
{
public:
	FCustomNavTileMovingObstacle(const FCustomNavTileTestEnv& InEnv, const FVector& InCenter);

	/** Puts the box where it is in Frame and reports the change, as a moving actor would. */
	void MoveTo(int32 Frame);

private:
	/** Two cells, so every frame changes the mesh [cm]. */
	static constexpr double StepPerFrame = 40.0;
	/** Distance between the turning points; both are inside the outer half of their tiles [cm]. */
	static constexpr double TravelLength = 1920.0;
	static constexpr double HalfSize = 80.0;

	[[nodiscard]] FVector GetPosition(int32 Frame) const;

	const FCustomNavTileTestEnv& Env;
	FVector Center;
	/** Where the box is now; invalid before the first move. */
	FBox Bounds = FBox(ForceInit);
};

#endif
