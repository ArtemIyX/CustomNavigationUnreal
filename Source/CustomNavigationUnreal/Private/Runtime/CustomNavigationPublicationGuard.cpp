// Created by Stalker7274

#include "Runtime/CustomNavigationPublicationGuard.h"
#include "Data/Struct/CustomNavigationPublicationCandidate.h"
#include "Data/Struct/CustomNavigationRuntimeRegion.h"

ECustomNavPublicationVerdict FCustomNavPublicationGuard::CheckCandidate(
	const FCustomNavRuntimeRegion& Region, const FCustomNavPublicationCandidate& Candidate)
{
	if (Region.InstanceId != Candidate.RegionInstanceId || Region.BuildId != Candidate.BuildId
		|| Region.Revision != Candidate.Revision)
	{
		return ECustomNavPublicationVerdict::OtherBuild;
	}
	if (Region.CoordinateFrame != Candidate.CoordinateFrame || Region.GridRevision != Candidate.GridRevision)
	{
		return ECustomNavPublicationVerdict::OtherGrid;
	}
	TSet<FIntPoint> Coordinates;
	Coordinates.Reserve(Candidate.Tiles.Num());
	for (const FCustomNavTileOutputPtr& Tile : Candidate.Tiles)
	{
		if (!Tile.IsValid() || Coordinates.Contains(Tile->Coord))
		{
			return ECustomNavPublicationVerdict::OtherTileSet;
		}
		Coordinates.Add(Tile->Coord);
		const ECustomNavPublicationVerdict Verdict = CheckTile(Region, *Tile, Tile->CoverageRevision);
		if (Verdict != ECustomNavPublicationVerdict::Current)
		{
			return Verdict;
		}
	}
	const bool bIsTileSetCurrent = !Candidate.bIsWholeRegion || HasTileCount(Region, Candidate.Tiles.Num());
	return bIsTileSetCurrent ? ECustomNavPublicationVerdict::Current : ECustomNavPublicationVerdict::OtherTileSet;
}

ECustomNavPublicationVerdict FCustomNavPublicationGuard::CheckTile(
	const FCustomNavRuntimeRegion& Region, const FCustomNavTileOutput& Tile, const FRevision CoverageRevision)
{
	if (Region.Residency.Mode == ECustomNavTileResidency::CallerDriven)
	{
		return CheckResidentTile(Region, Tile);
	}
	if (Region.Mode == ECustomNavRegionMode::Streaming)
	{
		return CheckStreamingTile(Region, Tile, CoverageRevision);
	}
	// The tiles of a full region have no identity of their own; an update names the ones it changes.
	return Region.Pending.DirtyTiles.Contains(Tile.Coord) ? ECustomNavPublicationVerdict::OtherInput
														  : ECustomNavPublicationVerdict::Current;
}

bool FCustomNavPublicationGuard::HasSameInputs(
	const FCustomNavCoordinateInputMapPtr& Inputs, const TArray<FCustomNavTileContributor>& Contributors)
{
	for (const FCustomNavTileContributor& Contributor : Contributors)
	{
		const FCustomNavCoordinateInput* const Input = Inputs.IsValid() ? Inputs->Find(Contributor.Coord) : nullptr;
		const uint64 Revision = Input != nullptr ? Input->Revision : 0;
		if (Revision != Contributor.InputRevision)
		{
			return false;
		}
	}
	return true;
}

ECustomNavPublicationVerdict FCustomNavPublicationGuard::CheckResidentTile(
	const FCustomNavRuntimeRegion& Region, const FCustomNavTileOutput& Tile)
{
	const FCustomNavResidentTileMapPtr& ResidentTiles = Region.Residency.ResidentTiles;
	const uint64* const Generation = ResidentTiles.IsValid() ? ResidentTiles->Find(Tile.Coord) : nullptr;
	if (Generation == nullptr || *Generation != Tile.Generation)
	{
		return ECustomNavPublicationVerdict::OtherGeneration;
	}
	if (!HasSameInputs(Region.Residency.Inputs, Tile.InputContributors))
	{
		return ECustomNavPublicationVerdict::OtherInput;
	}
	uint64 DesiredRevision = *Generation;
	for (const FCustomNavTileContributor& Contributor : Tile.InputContributors)
	{
		DesiredRevision = FMath::Max(DesiredRevision, Contributor.InputRevision);
	}
	return DesiredRevision == Tile.DesiredRevision ? ECustomNavPublicationVerdict::Current
												   : ECustomNavPublicationVerdict::OtherInput;
}

ECustomNavPublicationVerdict FCustomNavPublicationGuard::CheckStreamingTile(
	const FCustomNavRuntimeRegion& Region, const FCustomNavTileOutput& Tile, const FRevision CoverageRevision)
{
	const FCustomNavTileSlot* const Slot = Region.TileSlots.Find(Tile.Coord);
	if (Slot == nullptr || !Slot->bIsBakeable || Slot->Target.Generation != Tile.Generation)
	{
		return ECustomNavPublicationVerdict::OtherGeneration;
	}
	const bool bIsInputCurrent =
		!Slot->Target.IsReadingRegistry()
		|| Region.GeometryRegistry.IsCurrent(Region.Grid, Tile.Coord, Tile.InputContributors, CoverageRevision);
	if (!bIsInputCurrent)
	{
		return ECustomNavPublicationVerdict::OtherInput;
	}
	return Slot->Target.DesiredRevision == Tile.DesiredRevision ? ECustomNavPublicationVerdict::Current
																: ECustomNavPublicationVerdict::OtherTileRevision;
}

bool FCustomNavPublicationGuard::HasTileCount(const FCustomNavRuntimeRegion& Region, const int32 NumTiles)
{
	if (Region.Residency.Mode == ECustomNavTileResidency::CallerDriven)
	{
		return Region.Residency.NumResidentTiles() == NumTiles;
	}
	if (Region.Mode != ECustomNavRegionMode::Streaming)
	{
		return true;
	}
	int32 NumBakeable = 0;
	for (const TPair<FIntPoint, FCustomNavTileSlot>& Pair : Region.TileSlots)
	{
		NumBakeable += Pair.Value.bIsBakeable ? 1 : 0;
	}
	return NumBakeable == NumTiles;
}
