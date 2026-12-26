// Created by Stalker7274

#include "Runtime/CustomNavigationBuildWork.h"
#include "Build/CustomNavigationTiledRegion.h"
#include "Data/Struct/CustomNavigationBuildOutcome.h"
#include "Data/Struct/CustomNavigationBuildTurn.h"
#include "Data/Struct/CustomNavigationPublicationCandidate.h"
#include "Data/Struct/CustomNavigationTileOutput.h"
#include "Query/CustomNavigationDetourMesh.h"
#include "Runtime/CustomNavigationRuntimeProbe.h"
#include "Runtime/CustomNavigationRuntimeState.h"

FCustomNavBuildWork::FCustomNavBuildWork(FCustomNavRuntimeState& InState, const FProbePtr& InProbe)
	: State(InState)
	, Probe(InProbe)
{
}

bool FCustomNavBuildWork::RunNext()
{
	FCustomNavBuildTurn Turn;
	if (!State.BeginBuildTurn(Turn))
	{
		return false;
	}
	if (!Turn.Build->Absorb(Turn))
	{
		State.EndBuildTurn(Turn, Turn.Build->GetCacheBytes());
		return true;
	}
	FIntPoint Coord;
	if (Turn.Build->FindNextTile(Coord))
	{
		BakeTile(Turn, Coord);
	}
	else if (!Turn.Build->RedirtyStaleTiles(Turn))
	{
		const FCustomNavBuildOutcome Outcome = Turn.Build->Assemble(Turn);
		if (Outcome.Status != ECustomNavBuildStatus::Cancelled)
		{
			FinishRegion(Turn, Outcome);
		}
	}
	State.EndBuildTurn(Turn, Turn.Build->GetCacheBytes());
	return true;
}

void FCustomNavBuildWork::BakeTile(FCustomNavBuildTurn& Turn, const FIntPoint& Coord)
{
	const FTileOutputRef Output = Turn.Build->FreezeTile(Turn, Coord);
	const TSharedPtr<FCustomNavCancellation, ESPMode::ThreadSafe> Cancellation = State.BeginBake(Turn, *Output);
	if (!Cancellation.IsValid())
	{
		return;
	}
	if (Probe.IsValid())
	{
		Probe->OnBakeStarting(FCustomNavRegionBuild::MakeToken(Turn, *Output), *Cancellation);
	}
	Turn.Build->BakeTile(Turn, *Cancellation, *Output);
#if WITH_DEV_AUTOMATION_TESTS
	if (Probe.IsValid())
	{
		Probe->OnTileBaked();
	}
#endif
	if (Output->Status == ECustomNavBuildStatus::Cancelled)
	{
		// The tile stays dirty. Whoever cancelled the bake already ended or replaced the build.
		return;
	}
	if (Output->Status == ECustomNavBuildStatus::Success || FCustomNavTiledRegion::IsEmptyStatus(Output->Status))
	{
		StageTile(Turn, Output);
		return;
	}
	FailTile(Turn, Output);
}

void FCustomNavBuildWork::StageTile(FCustomNavBuildTurn& Turn, const FTileOutputRef& Output)
{
	// A refused tile stays dirty. The change that made it stale already asked for another bake if one is still wanted.
	if (!State.CanStage(Turn, *Output) || Turn.Build->TryStage(Output))
	{
		return;
	}
	FCustomNavBuildOutcome Outcome;
	Outcome.Status = ECustomNavBuildStatus::BuildFailed;
	Outcome.Diagnostics.Error(ECustomNavDiagnosticCode::TileAssemblyFailed, FCustomNavTiledRegion::StageName,
		TEXT("Tile data exceeds the region staging budget"));
	FinishFailedTile(Turn, Output, Outcome);
}

void FCustomNavBuildWork::FailTile(FCustomNavBuildTurn& Turn, const FTileOutputRef& Output)
{
	const FCustomNavDiagnostic* const FirstError = Output->Diagnostics.FirstError();
	const FString FailedStage = FirstError != nullptr ? FirstError->Stage.ToString() : FString(TEXT("unknown"));
	FCustomNavBuildOutcome Outcome;
	Outcome.Status = Output->Status;
	Outcome.Diagnostics.Error(ECustomNavDiagnosticCode::TileBuildFailed, FCustomNavTiledRegion::StageName,
		FString::Printf(TEXT("Tile (%d, %d) failed at stage %s; the build is discarded"), Output->Coord.X,
			Output->Coord.Y, *FailedStage));
	Outcome.Diagnostics.Append(Output->Diagnostics);
	FinishFailedTile(Turn, Output, Outcome);
}

void FCustomNavBuildWork::FinishRegion(FCustomNavBuildTurn& Turn, const FCustomNavBuildOutcome& Outcome)
{
	const FCandidateRef Candidate = MakeCandidate(Turn, Outcome);
	Candidate->Tiles = Turn.Build->GetAssembledTiles(Turn);
	Candidate->bIsWholeRegion = true;
	Finish(Turn, Candidate);
}

void FCustomNavBuildWork::FinishFailedTile(
	FCustomNavBuildTurn& Turn, const FTileOutputRef& Output, const FCustomNavBuildOutcome& Outcome)
{
	const FCandidateRef Candidate = MakeCandidate(Turn, Outcome);
	Candidate->Tiles.Add(Output);
	Finish(Turn, Candidate);
}

FCustomNavBuildWork::FCandidateRef FCustomNavBuildWork::MakeCandidate(
	const FCustomNavBuildTurn& Turn, const FCustomNavBuildOutcome& Outcome)
{
	const FCandidateRef Candidate = MakeShared<FCustomNavPublicationCandidate, ESPMode::ThreadSafe>();
	Candidate->Key = Turn.Request.Key;
	Candidate->RegionInstanceId = Turn.RegionInstanceId;
	Candidate->CoordinateFrame = Turn.CoordinateFrame;
	Candidate->GridRevision = Turn.GridRevision;
	Candidate->Revision = Turn.Revision;
	Candidate->BuildId = Turn.BuildId;
	Candidate->Outcome = Outcome;
	if (Outcome.Mesh.IsValid())
	{
		const FCustomNavRegionMesh& Mesh = *Outcome.Mesh;
		const int64 NativeBytes =
			Mesh.DetourMesh.IsValid() ? static_cast<int64>(Mesh.DetourMesh->GetAllocatedSize()) : 0;
		Candidate->MeshBytes.NativeBytes = NativeBytes;
		Candidate->MeshBytes.RegionBytes =
			static_cast<int64>(sizeof(FCustomNavRegionMesh) + Mesh.GetAllocatedSize()) - NativeBytes;
	}
	return Candidate;
}

void FCustomNavBuildWork::Finish(FCustomNavBuildTurn& Turn, const FCandidateRef& Candidate)
{
	State.ReleaseGeometry(Turn);
#if WITH_DEV_AUTOMATION_TESTS
	if (Candidate->bIsWholeRegion && Probe.IsValid())
	{
		if (Probe->ConsumeStaleCandidate() && !Candidate->Tiles.IsEmpty())
		{
			const TSharedRef<FCustomNavTileOutput, ESPMode::ThreadSafe> Stale =
				MakeShared<FCustomNavTileOutput, ESPMode::ThreadSafe>(*Candidate->Tiles[0]);
			++Stale->DesiredRevision;
			Candidate->Tiles[0] = Stale;
			Candidate->bIsInjectedStale = true;
		}
		Probe->OnBuildReadyToPublish(Candidate);
	}
#endif
	if (!State.FinishBuild(Turn, *Candidate))
	{
		// A newer submission took over. The tiles it does not touch keep their results for the next publication.
		return;
	}
	const ECustomNavBuildStatus Status = Candidate->Outcome.Status;
	if (Status == ECustomNavBuildStatus::Success || FCustomNavTiledRegion::IsEmptyStatus(Status))
	{
		Turn.Build->Commit(Turn.Revision);
		return;
	}
	Turn.Build->Discard();
}
