// Created by Stalker7274

#include "Runtime/CustomNavigationRegionBuild.h"
#include "Data/Struct/CustomNavigationBuildTurn.h"
#include "HAL/PlatformTime.h"

TSharedRef<FCustomNavTileOutput, ESPMode::ThreadSafe> FCustomNavRegionBuild::FreezeTile(
	const FCustomNavBuildTurn& Turn, const FIntPoint& Coord) const
{
	const uint64 StartCycles = FPlatformTime::Cycles64();
	const TSharedRef<FCustomNavTileOutput, ESPMode::ThreadSafe> Output =
		MakeShared<FCustomNavTileOutput, ESPMode::ThreadSafe>();
	Output->Coord = Coord;
	Output->SourceRevision = Turn.Revision;
	if (Turn.Residency == ECustomNavTileResidency::CallerDriven)
	{
		FreezeResidentTile(Turn, *Output);
	}
	else if (Mode == ECustomNavRegionMode::Streaming)
	{
		FreezeStreamingTile(Turn, *Output);
	}
	Output->CollectMs = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - StartCycles);
	return Output;
}

void FCustomNavRegionBuild::FreezeStreamingTile(const FCustomNavBuildTurn& Turn, FCustomNavTileOutput& Output) const
{
	const FCustomNavBuilderTile& Tile = LoadedTiles.FindChecked(Output.Coord);
	Output.Generation = Tile.Generation;
	Output.DesiredRevision = Tile.DesiredRevision;
	if (Tile.Source == ECustomNavTileInputSource::Registry)
	{
		FreezeRegistryTile(Turn, Output);
		return;
	}
	Output.InputRevision = Tile.InputRevision;
}

FCustomNavRegionBuild::FRevision FCustomNavRegionBuild::GetLatestInput(
	const TArray<FCustomNavTileContributor>& Contributors)
{
	FRevision Latest = 0;
	for (const FCustomNavTileContributor& Contributor : Contributors)
	{
		Latest = FMath::Max(Latest, Contributor.InputRevision);
	}
	return Latest;
}

bool FCustomNavRegionBuild::HasTileIdentity(const FCustomNavBuildTurn& Turn)
{
	return Turn.Residency == ECustomNavTileResidency::CallerDriven || Turn.Mode == ECustomNavRegionMode::Streaming;
}

bool FCustomNavRegionBuild::IsOutputCurrent(const FCustomNavBuildTurn& Turn, const FCustomNavTileOutput& Output) const
{
	return Turn.Residency == ECustomNavTileResidency::CallerDriven ? IsResidentOutputCurrent(Turn, Output)
																   : IsStreamingOutputCurrent(Turn, Output);
}

bool FCustomNavRegionBuild::IsStreamingOutputCurrent(
	const FCustomNavBuildTurn& Turn, const FCustomNavTileOutput& Output) const
{
	const FCustomNavBuilderTile* const Tile = LoadedTiles.Find(Output.Coord);
	if (Tile == nullptr || Tile->Generation != Output.Generation || Tile->DesiredRevision != Output.DesiredRevision)
	{
		return false;
	}
	return Tile->Source != ECustomNavTileInputSource::Registry
		|| Turn.GeometryRegistry.IsCurrent(
			Tiles.GetGrid(), Output.Coord, Output.InputContributors, Output.CoverageRevision);
}

TArray<FCustomNavTileOutputPtr> FCustomNavRegionBuild::GetAssembledTiles(const FCustomNavBuildTurn& Turn) const
{
	TArray<FCustomNavTileOutputPtr> Outputs;
	if (!HasTileIdentity(Turn))
	{
		return Outputs;
	}
	const TArray<FCustomNavTileCandidate> Candidates = Turn.Residency == ECustomNavTileResidency::CallerDriven
														 ? Tiles.ComposeCandidates(GetResidentTiles())
														 : Tiles.ComposeCandidates();
	Outputs.Reserve(Candidates.Num());
	for (const FCustomNavTileCandidate& Candidate : Candidates)
	{
		Outputs.Add(Candidate.Output);
	}
	return Outputs;
}

bool FCustomNavRegionBuild::RedirtyStaleTiles(const FCustomNavBuildTurn& Turn)
{
	TArray<FIntPoint> StaleTiles;
	for (const FCustomNavTileOutputPtr& Output : GetAssembledTiles(Turn))
	{
		if (!IsOutputCurrent(Turn, *Output))
		{
			StaleTiles.Add(Output->Coord);
		}
	}
	if (StaleTiles.IsEmpty())
	{
		return false;
	}
	// Accepted changes cancel and drop the results they make stale, so this is a runtime bug. Baking the tiles again
	// still keeps a stale result out of the navmesh and the region publishable.
	ensureMsgf(false, TEXT("%d tiles of %s were baked for a load, revision or input that is not current"),
		StaleTiles.Num(), *Turn.Request.Key.ToString());
	Tiles.MarkDirty(StaleTiles, Turn.Revision);
	return true;
}
