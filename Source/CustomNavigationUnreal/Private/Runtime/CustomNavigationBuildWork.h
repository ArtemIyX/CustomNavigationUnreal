// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Runtime/CustomNavigationWork.h"

class FCustomNavRuntimeState;
class ICustomNavRuntimeProbe;
struct FCustomNavBuildOutcome;
struct FCustomNavBuildTurn;
struct FCustomNavTileOutput;

/** Work of the builder thread. One unit takes a region and either bakes one of its tiles or publishes it. */
class FCustomNavBuildWork final : public ICustomNavWork
{
public:
	using FProbePtr = TSharedPtr<ICustomNavRuntimeProbe, ESPMode::ThreadSafe>;

	/** @param InState Must outlive this object. */
	FCustomNavBuildWork(FCustomNavRuntimeState& InState, const FProbePtr& InProbe);

	virtual bool RunNext() override;

private:
	void BakeTile(FCustomNavBuildTurn& Turn, const FIntPoint& Coord);
	/** Ends the build because one of its tiles failed, so the region never mixes tiles of two revisions. */
	void FailTile(FCustomNavBuildTurn& Turn, const FCustomNavTileOutput& Output);
	void Finish(FCustomNavBuildTurn& Turn, const FCustomNavBuildOutcome& Outcome);

	FCustomNavRuntimeState& State;
	const FProbePtr Probe;
};
