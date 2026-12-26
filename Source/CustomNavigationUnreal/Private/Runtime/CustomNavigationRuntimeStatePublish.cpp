// Created by Stalker7274

#include "Data/Struct/CustomNavigationBuildTurn.h"
#include "Data/Struct/CustomNavigationPublicationCandidate.h"
#include "Runtime/CustomNavigationPublicationGuard.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "Misc/ScopeLock.h"

TSharedPtr<FCustomNavCancellation, ESPMode::ThreadSafe> FCustomNavRuntimeState::BeginBake(
	const FCustomNavBuildTurn& Turn, const FCustomNavTileOutput& Tile)
{
	const TSharedRef<FCustomNavCancellation, ESPMode::ThreadSafe> Cancellation =
		MakeShared<FCustomNavCancellation, ESPMode::ThreadSafe>();
	ECustomNavPublicationVerdict Verdict = ECustomNavPublicationVerdict::Current;
	{
		FCustomNavReleasedData Released;
		const FScopeLock ScopeLock(&Lock);
		FCustomNavRuntimeRegion* const Region = FindTurnRegion(Turn);
		if (Region == nullptr)
		{
			return nullptr;
		}
		Verdict = FCustomNavPublicationGuard::CheckTile(*Region, Tile, Tile.CoverageRevision);
		if (Verdict == ECustomNavPublicationVerdict::Current)
		{
			Region->RunningBake.Coord = Tile.Coord;
			Region->RunningBake.Cancellation = Cancellation;
			return Cancellation;
		}
		RestartBuilder(*Region, Released);
	}
	ReportStaleResult(Turn, Verdict);
	return nullptr;
}

bool FCustomNavRuntimeState::CanStage(const FCustomNavBuildTurn& Turn, const FCustomNavTileOutput& Tile)
{
	ECustomNavPublicationVerdict Verdict = ECustomNavPublicationVerdict::Current;
	{
		FCustomNavReleasedData Released;
		const FScopeLock ScopeLock(&Lock);
		FCustomNavRuntimeRegion* const Region = FindInstance(Turn.Request.Key, Turn.RegionInstanceId);
		if (Region == nullptr || Region->Build != Turn.Build || Region->GridRevision != Turn.GridRevision)
		{
			return false;
		}
		Verdict = FCustomNavPublicationGuard::CheckTile(*Region, Tile, Tile.CoverageRevision);
		if (Verdict == ECustomNavPublicationVerdict::Current)
		{
			return true;
		}
		if (Region->BuildId != Turn.BuildId)
		{
			return false;
		}
		RestartBuilder(*Region, Released);
	}
	ReportStaleResult(Turn, Verdict);
	return false;
}

bool FCustomNavRuntimeState::FinishBuild(
	const FCustomNavBuildTurn& Turn, const FCustomNavPublicationCandidate& Candidate)
{
	ECustomNavPublicationVerdict Verdict = ECustomNavPublicationVerdict::Current;
	{
		FCustomNavReleasedData Released;
		const FScopeLock ScopeLock(&Lock);
		FCustomNavRuntimeRegion* const Region = FindTurnRegion(Turn);
		if (Region == nullptr)
		{
			return false;
		}
		Verdict = TryPublish(*Region, Candidate, Released);
		if (Verdict == ECustomNavPublicationVerdict::Current)
		{
			return true;
		}
		RestartBuilder(*Region, Released);
	}
#if WITH_DEV_AUTOMATION_TESTS
	if (!Candidate.bIsInjectedStale)
#endif
	{
		ReportStaleResult(Turn, Verdict);
	}
	return false;
}

ECustomNavPublicationVerdict FCustomNavRuntimeState::TryPublish(
	FCustomNavRuntimeRegion& Region, const FCustomNavPublicationCandidate& Candidate, FCustomNavReleasedData& Released)
{
	const ECustomNavPublicationVerdict Verdict = FCustomNavPublicationGuard::CheckCandidate(Region, Candidate);
	if (Verdict != ECustomNavPublicationVerdict::Current)
	{
		return Verdict;
	}
	ResolveBuild(Region, Candidate.Outcome.Status, Candidate.Outcome.Diagnostics, Released);
	RetireMesh(Region, Released);
	Region.Outcome = Candidate.Outcome;
	Region.MeshBytes = Candidate.MeshBytes;
	return Verdict;
}

void FCustomNavRuntimeState::RestartBuilder(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released)
{
	const bool bIsCallerDriven = Region.Residency.Mode == ECustomNavTileResidency::CallerDriven;
	// A full region gave up its geometry before it published, and only its build id could make it stale.
	check(bIsCallerDriven || Region.Mode == ECustomNavRegionMode::Streaming);
	Region.Pending.bIsReset = true;
	if (bIsCallerDriven)
	{
		Region.Pending.DirtyTiles.Empty();
		Region.Pending.UnloadedTiles.Empty();
		Region.Pending.LoadedTiles =
			Region.Residency.ResidentTiles.IsValid() ? *Region.Residency.ResidentTiles : FCustomNavResidentTileMap();
		return;
	}
	for (const TPair<FIntPoint, FCustomNavTileSlot>& Pair : Region.TileSlots)
	{
		StageTile(Region, Pair.Key, Released);
	}
}

void FCustomNavRuntimeState::ReportStaleResult(
	const FCustomNavBuildTurn& Turn, const ECustomNavPublicationVerdict Verdict)
{
	ensureMsgf(false, TEXT("The current build of %s made a stale result (verdict %d)"), *Turn.Request.Key.ToString(),
		static_cast<int32>(Verdict));
}

#if WITH_DEV_AUTOMATION_TESTS
ECustomNavPublicationVerdict FCustomNavRuntimeState::ReplayCandidateForTesting(
	const FCustomNavPublicationCandidate& Candidate)
{
	FCustomNavPublicationCandidate Replayed = Candidate;
	FCustomNavReleasedData Released;
	const FScopeLock ScopeLock(&Lock);
	FCustomNavRuntimeRegion* const Region = FindInstance(Candidate.Key, Candidate.RegionInstanceId);
	if (Region == nullptr)
	{
		return ECustomNavPublicationVerdict::OtherBuild;
	}
	// An unfinished build would lose its id to the replay, and a full region has no tiles to check.
	check(Region->BuildId == FCustomNavRequestHandle::InvalidId);
	check(Region->Residency.Mode == ECustomNavTileResidency::CallerDriven
		  || Region->Mode == ECustomNavRegionMode::Streaming);
	Replayed.BuildId = Region->BuildId;
	Replayed.Revision = Region->Revision;
	return TryPublish(*Region, Replayed, Released);
}
#endif
