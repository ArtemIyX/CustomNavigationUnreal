// Created by Stalker7274

#include "Runtime/CustomNavigationRegionBuild.h"
#include "Build/CustomNavigationTileAssembler.h"
#include "Data/Struct/CustomNavigationBuildOutcome.h"
#include "Data/Struct/CustomNavigationBuildTurn.h"
#include "Data/Struct/CustomNavigationTileAssemblyInput.h"
#include "Runtime/CustomNavigationPublicationGuard.h"

void FCustomNavRegionBuild::AbsorbResidency(const FCustomNavBuildTurn& Turn)
{
	const FCustomNavPendingInput& Pending = Turn.Pending;
	if (Pending.bIsReset)
	{
		Reset(Turn);
	}
	// Unloads first: a tile unloaded and loaded again since the last turn starts over at its new generation.
	for (const FIntPoint& Coord : Pending.UnloadedTiles)
	{
		Generations.Remove(Coord);
		Tiles.Remove(Coord);
	}
	TArray<FIntPoint> DirtyTiles;
	DirtyTiles.Reserve(Pending.LoadedTiles.Num() + Pending.DirtyTiles.Num());
	for (const TPair<FIntPoint, uint64>& Loaded : Pending.LoadedTiles)
	{
		Generations.Add(Loaded.Key, Loaded.Value);
		DirtyTiles.Add(Loaded.Key);
	}
	for (const FIntPoint& Coord : Pending.DirtyTiles)
	{
		if (Generations.Contains(Coord) && !Pending.LoadedTiles.Contains(Coord))
		{
			DirtyTiles.Add(Coord);
		}
	}
	Tiles.MarkDirty(DirtyTiles, Turn.Revision);
}

void FCustomNavRegionBuild::FreezeResidentTile(const FCustomNavBuildTurn& Turn, FCustomNavTileOutput& Output) const
{
	Output.Generation = Generations.FindRef(Output.Coord);
	TArray<FIntPoint> InputTiles;
	Tiles.GetGrid().FindInputTiles(Output.Coord, InputTiles);
	Output.InputContributors.Reserve(InputTiles.Num());
	for (const FIntPoint& InputCoord : InputTiles)
	{
		FCustomNavTileContributor& Contributor = Output.InputContributors.AddDefaulted_GetRef();
		Contributor.Coord = InputCoord;
		const FCustomNavCoordinateInput* const Input = Turn.Inputs.IsValid() ? Turn.Inputs->Find(InputCoord) : nullptr;
		if (Input != nullptr)
		{
			Contributor.State = Input->Geometry->GetChunks().IsEmpty() ? ECustomNavTileGeometryState::ExplicitlyEmpty
																	   : ECustomNavTileGeometryState::Available;
			Contributor.InputRevision = Input->Revision;
		}
	}
	Output.InputRevision = GetLatestInput(Output.InputContributors);
	Output.DesiredRevision = FMath::Max(Output.Generation, Output.InputRevision);
}

bool FCustomNavRegionBuild::FindResidentSources(
	const FCustomNavBuildTurn& Turn, FTileSources& OutSources, FCustomNavTileOutput& Output) const
{
	for (const FCustomNavTileContributor& Contributor : Output.InputContributors)
	{
		// Admission refuses a resident tile without its inputs, so this is a bug in the runtime.
		if (!ensure(Contributor.State != ECustomNavTileGeometryState::Missing))
		{
			Output.Status = ECustomNavBuildStatus::InvalidInput;
			AddMissingInput(Output.Coord, Contributor.Coord, Output.Diagnostics);
			return false;
		}
		const FCustomNavCoordinateInput& Input = Turn.Inputs->FindChecked(Contributor.Coord);
		for (const FCustomNavGeometryChunkPtr& Chunk : Input.Geometry->GetChunks())
		{
			OutSources.Add(Chunk.Get());
		}
	}
	return true;
}

TArray<FIntPoint> FCustomNavRegionBuild::GetResidentTiles() const
{
	TArray<FIntPoint> Coords;
	Coords.Reserve(Generations.Num());
	for (const FIntPoint& Coord : Tiles.GetGrid().GetAllTiles())
	{
		if (Generations.Contains(Coord))
		{
			Coords.Add(Coord);
		}
	}
	return Coords;
}

bool FCustomNavRegionBuild::IsResidentOutputCurrent(
	const FCustomNavBuildTurn& Turn, const FCustomNavTileOutput& Output) const
{
	const FRevision* const Generation = Generations.Find(Output.Coord);
	const bool bIsSameGeneration = Generation != nullptr && *Generation == Output.Generation;
	return bIsSameGeneration && FCustomNavPublicationGuard::HasSameInputs(Turn.Inputs, Output.InputContributors);
}

FCustomNavBuildOutcome FCustomNavRegionBuild::AssembleResident(const FCustomNavBuildTurn& Turn) const
{
	FCustomNavBuildOutcome Outcome;
	FCustomNavTileAssemblyInput Input;
	Input.Key = Turn.Request.Key;
	Input.Revision = Turn.Revision;
	Input.Grid = &Tiles.GetGrid();
	Input.Tiles = Tiles.ComposeCandidates(GetResidentTiles());
	Outcome.Diagnostics = FCustomNavTiledRegion::GatherDiagnostics(Input.Tiles);
	// Published even without walkable tiles: queries must tell unloaded coverage from loaded tiles without a surface.
	const FCustomNavCancellation& Cancellation = *Turn.PreparationCancellation;
	Outcome.Mesh = FCustomNavTileAssembler::Assemble(Input, Outcome.Diagnostics, &Cancellation);
	if (Cancellation.IsCancelled())
	{
		Outcome.Status = ECustomNavBuildStatus::Cancelled;
		return Outcome;
	}
	Outcome.Status = Outcome.Mesh.IsValid() ? ECustomNavBuildStatus::Success : ECustomNavBuildStatus::BuildFailed;
	return Outcome;
}
