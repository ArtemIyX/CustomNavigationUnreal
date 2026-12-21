// Created by Stalker7274

#include "Runtime/CustomNavigationRegionBuild.h"
#include "Build/CustomNavigationTileAssembler.h"
#include "Data/Struct/CustomNavigationBuildOutcome.h"
#include "Data/Struct/CustomNavigationBuildTurn.h"
#include "Data/Struct/CustomNavigationTileAssemblyInput.h"

void FCustomNavRegionBuild::AbsorbResidency(const FCustomNavBuildTurn& Turn)
{
	const FCustomNavPendingInput& Pending = Turn.Pending;
	if (Pending.bIsReset)
	{
		Tiles.Clear(Turn.Request.WorldBounds, Turn.Request.Settings);
		Generations.Empty();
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

bool FCustomNavRegionBuild::FindResidentSources(
	const FCustomNavBuildTurn& Turn, FTileSources& OutSources, FCustomNavTileOutput& Output) const
{
	Output.Generation = Generations.FindRef(Output.Coord);
	TArray<FIntPoint> InputTiles;
	Tiles.GetGrid().FindInputTiles(Output.Coord, InputTiles);
	for (const FIntPoint& InputCoord : InputTiles)
	{
		const FCustomNavCoordinateInput* const Input = Turn.Inputs.IsValid() ? Turn.Inputs->Find(InputCoord) : nullptr;
		// Admission refuses a resident tile without its inputs, so this is a bug in the runtime.
		if (!ensure(Input != nullptr))
		{
			Output.Status = ECustomNavBuildStatus::InvalidInput;
			Output.Diagnostics.Error(ECustomNavDiagnosticCode::TileInputMissing, FCustomNavTiledRegion::StageName,
				FString::Printf(TEXT("Tile (%d, %d) reads coordinate (%d, %d), which has no input"), Output.Coord.X,
					Output.Coord.Y, InputCoord.X, InputCoord.Y));
			return false;
		}
		Output.InputRevision = FMath::Max(Output.InputRevision, Input->Revision);
		for (const FCustomNavGeometryChunkPtr& Chunk : Input->Geometry->GetChunks())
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

TOptional<FCustomNavRegionBuild::FRevision> FCustomNavRegionBuild::FindInputRevision(
	const FCustomNavBuildTurn& Turn, const FIntPoint& Coord) const
{
	if (!Turn.Inputs.IsValid())
	{
		return NullOpt;
	}
	TArray<FIntPoint> InputTiles;
	Tiles.GetGrid().FindInputTiles(Coord, InputTiles);
	FRevision Revision = 0;
	for (const FIntPoint& InputCoord : InputTiles)
	{
		const FCustomNavCoordinateInput* const Input = Turn.Inputs->Find(InputCoord);
		if (Input == nullptr)
		{
			return NullOpt;
		}
		Revision = FMath::Max(Revision, Input->Revision);
	}
	return Revision;
}

bool FCustomNavRegionBuild::IsOutputCurrent(const FCustomNavBuildTurn& Turn, const FCustomNavTileOutput& Output) const
{
	const FRevision* const Generation = Generations.Find(Output.Coord);
	const TOptional<FRevision> InputRevision = FindInputRevision(Turn, Output.Coord);
	const bool bIsSameGeneration = Generation != nullptr && *Generation == Output.Generation;
	return bIsSameGeneration && InputRevision.IsSet() && InputRevision.GetValue() == Output.InputRevision;
}

bool FCustomNavRegionBuild::RedirtyStaleTiles(const FCustomNavBuildTurn& Turn)
{
	if (Turn.Residency != ECustomNavTileResidency::CallerDriven)
	{
		return false;
	}
	TArray<FIntPoint> StaleTiles;
	for (const FCustomNavTileCandidate& Candidate : Tiles.ComposeCandidates(GetResidentTiles()))
	{
		if (!IsOutputCurrent(Turn, *Candidate.Output))
		{
			StaleTiles.Add(Candidate.Output->Coord);
		}
	}
	if (StaleTiles.IsEmpty())
	{
		return false;
	}
	// Residency changes cancel and drop the results they make stale, so this is a runtime bug. Baking the tiles again
	// still keeps a stale result out of the navmesh and the region publishable.
	ensureMsgf(false, TEXT("%d tiles of %s were baked for a generation or input that is not current"), StaleTiles.Num(),
		*Turn.Request.Key.ToString());
	Tiles.MarkDirty(StaleTiles, Turn.Revision);
	return true;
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
