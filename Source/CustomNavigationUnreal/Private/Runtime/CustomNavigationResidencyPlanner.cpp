// Created by Stalker7274

#include "Runtime/CustomNavigationResidencyPlanner.h"
#include "Build/CustomNavigationTileGrid.h"
#include "Data/Struct/CustomNavigationResidencyChange.h"
#include "Data/Struct/CustomNavigationTileResidencyRequest.h"
#include "Runtime/CustomNavigationBuildRequestValidator.h"

FCustomNavResidencyPlanner::FCustomNavResidencyPlanner(const FCustomNavTileGrid& InGrid,
	const FCustomNavTileResidencyState& InCurrent, const FCustomNavTileResidencyRequest& InRequest)
	: Grid(InGrid)
	, Current(InCurrent)
	, Request(InRequest)
{
}

void FCustomNavResidencyPlanner::Plan(
	const TArray<FCustomNavGeometryLeasePtr>& Leases, FCustomNavResidencyChange& OutChange) const
{
	check(Leases.Num() == Request.SetGeometry.Num());
	TArray<FIntPoint> ChangedCoords;
	PlanInputs(Leases, OutChange, ChangedCoords);
	PlanTiles(OutChange);
	FindDirtyTiles(ChangedCoords, OutChange);
	FindMissingInputs(OutChange);
}

void FCustomNavResidencyPlanner::PlanInputs(const TArray<FCustomNavGeometryLeasePtr>& Leases,
	FCustomNavResidencyChange& Change, TArray<FIntPoint>& OutChangedCoords) const
{
	Change.Inputs = Current.Inputs.IsValid()
					  ? MakeShared<FCustomNavCoordinateInputMap, ESPMode::ThreadSafe>(*Current.Inputs)
					  : MakeShared<FCustomNavCoordinateInputMap, ESPMode::ThreadSafe>();
	OutChangedCoords.Reserve(Request.RemoveGeometry.Num() + Request.SetGeometry.Num());
	for (const FIntPoint& Coord : Request.RemoveGeometry)
	{
		if (Change.Inputs->Remove(Coord) > 0)
		{
			OutChangedCoords.Add(Coord);
			Change.bHasRemovedInput = true;
		}
	}
	for (int32 Index = 0; Index < Request.SetGeometry.Num(); ++Index)
	{
		const FIntPoint& Coord = Request.SetGeometry[Index].Coord;
		FCustomNavCoordinateInput& Input = Change.Inputs->Add(Coord);
		Input.Geometry = Leases[Index];
		OutChangedCoords.Add(Coord);
		Change.SetCoords.Add(Coord);
	}
}

void FCustomNavResidencyPlanner::PlanTiles(FCustomNavResidencyChange& Change) const
{
	Change.ResidentTiles = Current.ResidentTiles.IsValid()
							 ? MakeShared<FCustomNavResidentTileMap, ESPMode::ThreadSafe>(*Current.ResidentTiles)
							 : MakeShared<FCustomNavResidentTileMap, ESPMode::ThreadSafe>();
	for (const FIntPoint& Coord : Request.UnloadTiles)
	{
		if (Change.ResidentTiles->Remove(Coord) > 0)
		{
			Change.UnloadedTiles.Add(Coord);
		}
	}
	for (const FIntPoint& Coord : Request.LoadTiles)
	{
		if (!Change.ResidentTiles->Contains(Coord))
		{
			Change.ResidentTiles->Add(Coord);
			Change.LoadedTiles.Add(Coord);
		}
	}
}

void FCustomNavResidencyPlanner::FindDirtyTiles(
	const TArray<FIntPoint>& ChangedCoords, FCustomNavResidencyChange& Change) const
{
	TArray<FIntPoint> Readers;
	for (const FIntPoint& Coord : ChangedCoords)
	{
		// Reading is symmetric: the tiles that read Coord are the coordinates Coord's own tile reads.
		Grid.FindInputTiles(Coord, Readers);
		for (const FIntPoint& Reader : Readers)
		{
			if (Change.ResidentTiles->Contains(Reader) && !Change.LoadedTiles.Contains(Reader))
			{
				Change.DirtyTiles.Add(Reader);
			}
		}
	}
}

void FCustomNavResidencyPlanner::FindMissingInputs(FCustomNavResidencyChange& Change) const
{
	// Other resident tiles read the same inputs as before, which were complete.
	for (const FIntPoint& Coord : Change.LoadedTiles)
	{
		CheckTileInputs(Coord, Change);
	}
	for (const FIntPoint& Coord : Change.DirtyTiles)
	{
		CheckTileInputs(Coord, Change);
	}
}

void FCustomNavResidencyPlanner::CheckTileInputs(const FIntPoint& Coord, FCustomNavResidencyChange& Change) const
{
	TArray<FIntPoint> InputTiles;
	Grid.FindInputTiles(Coord, InputTiles);
	for (const FIntPoint& InputCoord : InputTiles)
	{
		if (Change.Inputs->Contains(InputCoord))
		{
			continue;
		}
		Change.MissingInputs.Error(ECustomNavDiagnosticCode::TileInputMissing,
			FCustomNavBuildRequestValidator::StageName,
			FString::Printf(TEXT("Resident tile (%d, %d) reads coordinate (%d, %d), which has no input"), Coord.X,
				Coord.Y, InputCoord.X, InputCoord.Y));
	}
}
