// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

class FCustomNavHardcodedGeometryProvider;

/** Ground for tests of the seams of FCustomNavTileTestEnv's region around the world origin; it covers the region. */
class FCustomNavTileSeamTerrain
{
public:
	/** Distance between a valley and the next crest along Y [cm]. */
	static constexpr double HillSpacing = 300.0;
	static constexpr double HillHeight = 100.0;

	/** Flat ground at height 0 before the seam through the origin with this normal and at StepHeight behind it. */
	static void AddStep(FCustomNavHardcodedGeometryProvider& Provider, const FVector& SeamNormal, double StepHeight);
	/** Flat ground at negative X; at positive X a ramp that rises by Rise from the region's minimum to its maximum Y. */
	static void AddFloorBesideRamp(FCustomNavHardcodedGeometryProvider& Provider, double Rise);
	/** Hills and valleys parallel to X, so both sides of the X seam have the same height everywhere. */
	static void AddHills(FCustomNavHardcodedGeometryProvider& Provider);
	[[nodiscard]] static double GetHillHeight(double Y);
	/** Flat ground; its part at negative X and negative Y is split along Y into strips with area ids of their own. */
	static void AddStrips(FCustomNavHardcodedGeometryProvider& Provider, int32 NumStrips);

private:
	/** Adds an upward-facing quad over Footprint that is at MinYHeight and MaxYHeight on its two edges parallel to X. */
	static void AddSlope(
		FCustomNavHardcodedGeometryProvider& Provider, const FBox2D& Footprint, double MinYHeight, double MaxYHeight);
};

#endif
