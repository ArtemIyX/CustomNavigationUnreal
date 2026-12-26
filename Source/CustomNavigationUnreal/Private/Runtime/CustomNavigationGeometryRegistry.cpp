// Created by Stalker7274

#include "Runtime/CustomNavigationGeometryRegistry.h"
#include "Build/CustomNavigationTileGrid.h"

const FCustomNavTileContribution FCustomNavGeometryRegistry::MissingContribution;

const FCustomNavTileContribution& FCustomNavGeometryRegistry::Get(const FIntPoint& Coord) const
{
	const FCustomNavTileContribution* const Found = Contributions.IsValid() ? Contributions->Find(Coord) : nullptr;
	return Found != nullptr ? *Found : MissingContribution;
}

FCustomNavTileContributionMapPtr FCustomNavGeometryRegistry::Set(
	const FIntPoint& Coord, const FCustomNavTileContribution& Contribution)
{
	const TSharedRef<FCustomNavTileContributionMap, ESPMode::ThreadSafe> Changed =
		Contributions.IsValid() ? MakeShared<FCustomNavTileContributionMap, ESPMode::ThreadSafe>(*Contributions)
								: MakeShared<FCustomNavTileContributionMap, ESPMode::ThreadSafe>();
	Changed->Add(Coord, Contribution);
	FCustomNavTileContributionMapPtr Old = MoveTemp(Contributions);
	Contributions = Changed;
	LatestRevision = Contribution.Revision;
	return Old;
}

FCustomNavTileContributionMapPtr FCustomNavGeometryRegistry::Reset()
{
	FCustomNavTileContributionMapPtr Old = MoveTemp(Contributions);
	Contributions.Reset();
	LatestRevision = 0;
	return Old;
}

TArray<FIntPoint> FCustomNavGeometryRegistry::FindMissingTiles(
	const FCustomNavTileGrid& Grid, const FIntPoint& TileCoord) const
{
	TArray<FIntPoint> RequiredTiles;
	Grid.FindInputTiles(TileCoord, RequiredTiles);
	TArray<FIntPoint> MissingTiles;
	for (const FIntPoint& Coord : RequiredTiles)
	{
		if (Get(Coord).State == ECustomNavTileGeometryState::Missing)
		{
			MissingTiles.Add(Coord);
		}
	}
	return MissingTiles;
}

TArray<FCustomNavTileContributor> FCustomNavGeometryRegistry::FindContributors(
	const FCustomNavTileGrid& Grid, const FIntPoint& TileCoord) const
{
	TArray<FIntPoint> RequiredTiles;
	Grid.FindInputTiles(TileCoord, RequiredTiles);
	TArray<FCustomNavTileContributor> Contributors;
	Contributors.Reserve(RequiredTiles.Num());
	for (const FIntPoint& Coord : Grid.GetAllTiles())
	{
		const FCustomNavTileContribution& Contribution = Get(Coord);
		if (!RequiredTiles.Contains(Coord) && !IsReaching(Grid, TileCoord, Contribution.Bounds))
		{
			continue;
		}
		FCustomNavTileContributor& Contributor = Contributors.AddDefaulted_GetRef();
		Contributor.Coord = Coord;
		Contributor.State = Contribution.State;
		Contributor.InputRevision = Contribution.Revision;
	}
	return Contributors;
}

bool FCustomNavGeometryRegistry::IsCurrent(const FCustomNavTileGrid& Grid, const FIntPoint& TileCoord,
	const TArray<FCustomNavTileContributor>& Contributors, const FRevision CoverageRevision) const
{
	for (const FCustomNavTileContributor& Contributor : Contributors)
	{
		const FCustomNavTileContribution& Contribution = Get(Contributor.Coord);
		if (Contribution.Revision != Contributor.InputRevision || Contribution.State != Contributor.State)
		{
			return false;
		}
	}
	return CoverageRevision == LatestRevision || !IsReachedSince(Grid, TileCoord, CoverageRevision);
}

bool FCustomNavGeometryRegistry::IsReachedSince(
	const FCustomNavTileGrid& Grid, const FIntPoint& TileCoord, const FRevision Revision) const
{
	if (!Contributions.IsValid())
	{
		return false;
	}
	for (const TPair<FIntPoint, FCustomNavTileContribution>& Pair : *Contributions)
	{
		if (Pair.Value.Revision > Revision && IsReaching(Grid, TileCoord, Pair.Value.Bounds))
		{
			return true;
		}
	}
	return false;
}

bool FCustomNavGeometryRegistry::IsReaching(
	const FCustomNavTileGrid& Grid, const FIntPoint& TileCoord, const FBox& Bounds)
{
	return Bounds.IsValid != 0 && Grid.GetClipBounds(TileCoord).Intersect(Bounds);
}

bool FCustomNavGeometryRegistry::IsRequired(
	const FCustomNavTileGrid& Grid, const FIntPoint& TileCoord, const FIntPoint& Coord)
{
	TArray<FIntPoint> RequiredTiles;
	Grid.FindInputTiles(TileCoord, RequiredTiles);
	return RequiredTiles.Contains(Coord);
}
