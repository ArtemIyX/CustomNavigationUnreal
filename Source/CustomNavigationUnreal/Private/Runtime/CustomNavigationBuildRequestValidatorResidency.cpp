// Created by Stalker7274

#include "Runtime/CustomNavigationBuildRequestValidator.h"
#include "Data/CustomNavigationTypes.h"
#include "Data/Struct/CustomNavigationTileResidencyRequest.h"

bool FCustomNavBuildRequestValidator::ValidateResidency(
	const FCustomNavTileResidencyRequest& Request, FCustomNavDiagnostics& Diagnostics)
{
	if (Request.Key.RegionId.IsNone())
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName, TEXT("The region has no id"));
		return false;
	}
	TArray<FIntPoint> SetCoords;
	if (!ValidateTileGeometry(Request.SetGeometry, SetCoords, Diagnostics))
	{
		return false;
	}
	FIntPoint Coord;
	if (FindSharedCoord(SetCoords, Request.RemoveGeometry, Coord))
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName,
			FString::Printf(TEXT("Coordinate (%d, %d) is both set and removed"), Coord.X, Coord.Y));
		return false;
	}
	if (FindSharedCoord(Request.LoadTiles, Request.UnloadTiles, Coord))
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName,
			FString::Printf(TEXT("Tile (%d, %d) is both loaded and unloaded"), Coord.X, Coord.Y));
		return false;
	}
	return true;
}

bool FCustomNavBuildRequestValidator::ValidateTileCoords(
	const FCustomNavTileResidencyRequest& Request, const FCustomNavTileGrid& Grid, FCustomNavDiagnostics& Diagnostics)
{
	TArray<FIntPoint> SetCoords;
	SetCoords.Reserve(Request.SetGeometry.Num());
	for (const FCustomNavTileGeometry& Tile : Request.SetGeometry)
	{
		SetCoords.Add(Tile.Coord);
	}
	return ValidateTileCoords(SetCoords, Grid, Diagnostics)
		&& ValidateTileCoords(Request.RemoveGeometry, Grid, Diagnostics)
		&& ValidateTileCoords(Request.LoadTiles, Grid, Diagnostics)
		&& ValidateTileCoords(Request.UnloadTiles, Grid, Diagnostics);
}

bool FCustomNavBuildRequestValidator::ValidateTileGeometry(
	const TArray<FCustomNavTileGeometry>& SetGeometry, TArray<FIntPoint>& OutCoords, FCustomNavDiagnostics& Diagnostics)
{
	TSet<FIntPoint> Seen;
	Seen.Reserve(SetGeometry.Num());
	OutCoords.Reserve(SetGeometry.Num());
	for (const FCustomNavTileGeometry& Tile : SetGeometry)
	{
		bool bIsAlreadySet = false;
		Seen.Add(Tile.Coord, &bIsAlreadySet);
		if (bIsAlreadySet)
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName,
				FString::Printf(TEXT("Coordinate (%d, %d) is set twice"), Tile.Coord.X, Tile.Coord.Y));
			return false;
		}
		if (!ValidateGeometry(Tile.Geometry, Diagnostics))
		{
			return false;
		}
		OutCoords.Add(Tile.Coord);
	}
	return true;
}

bool FCustomNavBuildRequestValidator::FindSharedCoord(
	const TArray<FIntPoint>& First, const TArray<FIntPoint>& Second, FIntPoint& OutCoord)
{
	if (First.IsEmpty() || Second.IsEmpty())
	{
		return false;
	}
	const TSet<FIntPoint> SecondSet(Second);
	for (const FIntPoint& Coord : First)
	{
		if (SecondSet.Contains(Coord))
		{
			OutCoord = Coord;
			return true;
		}
	}
	return false;
}

bool FCustomNavBuildRequestValidator::ValidateTileCoords(
	const TArray<FIntPoint>& Coords, const FCustomNavTileGrid& Grid, FCustomNavDiagnostics& Diagnostics)
{
	for (const FIntPoint& Coord : Coords)
	{
		if (!Grid.Contains(Coord))
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileCoordinate, StageName,
				FString::Printf(TEXT("Tile (%d, %d) is outside the %d x %d tile grid of the region"), Coord.X, Coord.Y,
					Grid.NumTilesX(), Grid.NumTilesY()));
			return false;
		}
	}
	return true;
}
