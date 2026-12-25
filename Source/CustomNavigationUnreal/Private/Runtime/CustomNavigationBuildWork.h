// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Runtime/CustomNavigationWork.h"

class FCustomNavRuntimeState;
class ICustomNavRuntimeProbe;
struct FCustomNavBuildOutcome;
struct FCustomNavBuildTurn;
struct FCustomNavPublicationCandidate;
struct FCustomNavTileOutput;

/** Work of the builder thread. One unit takes a region and either bakes one of its tiles or publishes it. */
class FCustomNavBuildWork final : public ICustomNavWork
{
public:
	using FProbePtr = TSharedPtr<ICustomNavRuntimeProbe, ESPMode::ThreadSafe>;
	using FCandidateRef = TSharedRef<FCustomNavPublicationCandidate, ESPMode::ThreadSafe>;
	using FTileOutputRef = TSharedRef<FCustomNavTileOutput, ESPMode::ThreadSafe>;

	/** @param InState Must outlive this object. */
	FCustomNavBuildWork(FCustomNavRuntimeState& InState, const FProbePtr& InProbe);

	virtual bool RunNext() override;

private:
	void BakeTile(FCustomNavBuildTurn& Turn, const FIntPoint& Coord);
	/** Keeps the tile for the publication, unless it was changed, unloaded or loaded again while it was baked. */
	void StageTile(FCustomNavBuildTurn& Turn, const FTileOutputRef& Output);
	/** Ends the build because one of its tiles failed, so the region never mixes tiles of two revisions. */
	void FailTile(FCustomNavBuildTurn& Turn, const FTileOutputRef& Output);
	void FinishRegion(FCustomNavBuildTurn& Turn, const FCustomNavBuildOutcome& Outcome);
	void FinishFailedTile(
		FCustomNavBuildTurn& Turn, const FTileOutputRef& Output, const FCustomNavBuildOutcome& Outcome);
	/** The outcome with the identity of the turn's build. Its tiles are still missing. */
	[[nodiscard]] static FCandidateRef MakeCandidate(
		const FCustomNavBuildTurn& Turn, const FCustomNavBuildOutcome& Outcome);
	void Finish(FCustomNavBuildTurn& Turn, const FCandidateRef& Candidate);

	FCustomNavRuntimeState& State;
	const FProbePtr Probe;
};
