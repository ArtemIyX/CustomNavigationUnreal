// Created by Stalker7274

#include "Runtime/CustomNavigationBuildWork.h"
#include "Build/CustomNavigationTiledRegion.h"
#include "Data/Struct/CustomNavigationBuildOutcome.h"
#include "Data/Struct/CustomNavigationBuildTurn.h"
#include "Data/Struct/CustomNavigationTileOutput.h"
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
			Finish(Turn, Outcome);
		}
	}
	State.EndBuildTurn(Turn, Turn.Build->GetCacheBytes());
	return true;
}

void FCustomNavBuildWork::BakeTile(FCustomNavBuildTurn& Turn, const FIntPoint& Coord)
{
	const TSharedPtr<FCustomNavCancellation, ESPMode::ThreadSafe> Cancellation = State.BeginBake(Turn, Coord);
	if (!Cancellation.IsValid())
	{
		return;
	}
	if (Probe.IsValid())
	{
		Probe->OnBakeStarting(FCustomNavRegionBuild::MakeToken(Turn, Coord), *Cancellation);
	}
	const FCustomNavTileOutputPtr Output = Turn.Build->BakeTile(Turn, Coord, *Cancellation);
	if (Output->Status == ECustomNavBuildStatus::Cancelled)
	{
		// The tile stays dirty. Whoever cancelled the bake already ended or replaced the build.
		return;
	}
	if (Output->Status == ECustomNavBuildStatus::Success || FCustomNavTiledRegion::IsEmptyStatus(Output->Status))
	{
		if (Turn.Build->TryStage(Output))
		{
			return;
		}
		FCustomNavBuildOutcome Outcome;
		Outcome.Status = ECustomNavBuildStatus::BuildFailed;
		Outcome.Diagnostics.Error(ECustomNavDiagnosticCode::TileAssemblyFailed, FCustomNavTiledRegion::StageName,
			TEXT("Tile data exceeds the region staging budget"));
		Finish(Turn, Outcome);
		return;
	}
	FailTile(Turn, *Output);
}

void FCustomNavBuildWork::FailTile(FCustomNavBuildTurn& Turn, const FCustomNavTileOutput& Output)
{
	const FCustomNavDiagnostic* const FirstError = Output.Diagnostics.FirstError();
	const FString FailedStage = FirstError != nullptr ? FirstError->Stage.ToString() : FString(TEXT("unknown"));
	FCustomNavBuildOutcome Outcome;
	Outcome.Status = Output.Status;
	Outcome.Diagnostics.Error(ECustomNavDiagnosticCode::TileBuildFailed, FCustomNavTiledRegion::StageName,
		FString::Printf(TEXT("Tile (%d, %d) failed at stage %s; the build is discarded"), Output.Coord.X,
			Output.Coord.Y, *FailedStage));
	Outcome.Diagnostics.Append(Output.Diagnostics);
	Finish(Turn, Outcome);
}

void FCustomNavBuildWork::Finish(FCustomNavBuildTurn& Turn, const FCustomNavBuildOutcome& Outcome)
{
	State.ReleaseGeometry(Turn);
	if (!State.FinishBuild(Turn, Outcome))
	{
		// A newer submission took over. The tiles it does not touch keep their results for the next publication.
		return;
	}
	if (Outcome.Status == ECustomNavBuildStatus::Success || FCustomNavTiledRegion::IsEmptyStatus(Outcome.Status))
	{
		Turn.Build->Commit(Turn.Revision);
		return;
	}
	Turn.Build->Discard();
}
