// Created by Stalker7274

#include "Runtime/CustomNavigationRegionBuild.h"
#include "Data/Struct/CustomNavigationBuildTurn.h"

void FCustomNavRegionBuild::FreezeRegistryTile(const FCustomNavBuildTurn& Turn, FCustomNavTileOutput& Output) const
{
	Output.InputContributors = Turn.GeometryRegistry.FindContributors(Tiles.GetGrid(), Output.Coord);
	Output.InputRevision = GetLatestInput(Output.InputContributors);
	Output.CoverageRevision = Turn.GeometryRegistry.GetLatestRevision();
}

bool FCustomNavRegionBuild::FindRegistrySources(
	const FCustomNavBuildTurn& Turn, FTileSources& OutSources, FCustomNavTileOutput& Output) const
{
	const FCustomNavTileGrid& Grid = Tiles.GetGrid();
	// Geometry that spans several coordinates may be declared for each of them; one copy is enough.
	TSet<const FCustomNavGeometryChunk*> KnownChunks;
	for (const FCustomNavTileContributor& Contributor : Output.InputContributors)
	{
		// The runtime unloads a tile from the builder while its input is missing, so this is a bug in the runtime.
		if (!ensure(Contributor.State != ECustomNavTileGeometryState::Missing))
		{
			Output.Status = ECustomNavBuildStatus::MissingInput;
			AddMissingInput(Output.Coord, Contributor.Coord, Output.Diagnostics);
			return false;
		}
		const FCustomNavTileContribution& Contribution = Turn.GeometryRegistry.Get(Contributor.Coord);
		if (FCustomNavGeometryRegistry::IsReaching(Grid, Output.Coord, Contribution.Bounds))
		{
			AppendSources(Contribution, Output.Coord, KnownChunks, OutSources);
		}
	}
	return true;
}

void FCustomNavRegionBuild::AppendSources(const FCustomNavTileContribution& Contribution, const FIntPoint& Coord,
	TSet<const FCustomNavGeometryChunk*>& InOutKnownChunks, FTileSources& InOutSources) const
{
	const TArray<FCustomNavGeometryChunkPtr>& Chunks = Contribution.Geometry->GetChunks();
	const TArray<FBox>& AllBounds = *Contribution.ChunkBounds;
	check(AllBounds.Num() == Chunks.Num());
	for (int32 Index = 0; Index < Chunks.Num(); ++Index)
	{
		if (!FCustomNavGeometryRegistry::IsReaching(Tiles.GetGrid(), Coord, AllBounds[Index]))
		{
			continue;
		}
		const FCustomNavGeometryChunkPtr& Chunk = Chunks[Index];
		bool bIsKnown = false;
		InOutKnownChunks.Add(Chunk.Get(), &bIsKnown);
		if (!bIsKnown)
		{
			InOutSources.Add(Chunk.Get());
		}
	}
}

void FCustomNavRegionBuild::AddMissingInput(
	const FIntPoint& Coord, const FIntPoint& MissingCoord, FCustomNavDiagnostics& Diagnostics)
{
	Diagnostics.Error(ECustomNavDiagnosticCode::TileInputMissing, FCustomNavTiledRegion::StageName,
		FString::Printf(TEXT("Tile (%d, %d) reads coordinate (%d, %d), which has no input"), Coord.X, Coord.Y,
			MissingCoord.X, MissingCoord.Y));
}
