// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Navigation/CustomNavigationTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

class FCustomNavTileTestEnv;
struct FCustomNavTileChurnEdit;
struct FCustomNavTileChurnReport;

/**
 * Runs one region through frames of a simulated clock while its geometry keeps changing. The order is that of a game
 * frame: gameplay changes geometry, then the scheduler applies finished builds and launches the next one. A job takes
 * one frame, so a change of the next frame still reaches it. Env must outlive the simulation.
 */
class FCustomNavTileChurnSimulation
{
public:
	static constexpr double FramesPerSecond = 60.0;

	/** Replaces the clock of Env's subsystem and gives it the default scheduling policy. */
	FCustomNavTileChurnSimulation(const FCustomNavTileTestEnv& InEnv, const FCustomNavRegionKey& InKey);

	/** Starts a frame; the caller changes geometry before EndFrame. */
	void BeginFrame();
	/** Finishes last frame's job, applies its result and launches the next one. */
	void EndFrame();
	/** Runs Seconds of frames with the repeated edit, which starts in the first frame. */
	FCustomNavTileChurnReport Run(double Seconds, const FCustomNavTileChurnEdit& Edit);
	/** Runs Seconds of frames without changes. */
	FCustomNavTileChurnReport RunQuiet(double Seconds);
	/** Repeats the edit until Count more results of the region were discarded. False if that takes too long. */
	[[nodiscard]] bool RunUntilDiscarded(const FCustomNavTileChurnEdit& Edit, int32 Count);

private:
	/** Gives up on RunUntilDiscarded after this long; several times the default latency limit [s]. */
	static constexpr double MaxWaitSeconds = 5.0;

	[[nodiscard]] static int32 CountFrames(double Seconds);
	void ApplyEdit(const FCustomNavTileChurnEdit& Edit, int32 Frame) const;

	const FCustomNavTileTestEnv& Env;
	FCustomNavRegionKey Key;
	TSharedRef<double> Time;
};

#endif
