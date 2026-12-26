// Created by Stalker7274

#include "Runtime/CustomNavigationRegionBuild.h"
#include "Build/CustomNavigationRecastBuilder.h"
#include "Build/CustomNavigationSnapshot.h"
#include "Build/CustomNavigationTileAssembler.h"
#include "Data/Struct/CustomNavigationBuildOutcome.h"
#include "Data/Struct/CustomNavigationBuildTurn.h"
#include "Data/Struct/CustomNavigationSnapshotTile.h"
#include "Data/Struct/CustomNavigationTileAssemblyInput.h"
#include "Data/Struct/CustomNavigationTileTarget.h"
#include "HAL/PlatformTime.h"

bool FCustomNavRegionBuild::Absorb(const FCustomNavBuildTurn& Turn)
{
	if (Turn.Residency == ECustomNavTileResidency::CallerDriven)
	{
		AbsorbResidency(Turn);
		return !Turn.PreparationCancellation->IsCancelled();
	}
	// The next turn inherits this dirty state even if the build was superseded before indexing its geometry.
	if (Turn.Pending.bIsReset)
	{
		Reset(Turn);
	}
	else if (!Turn.Pending.DirtyTiles.IsEmpty())
	{
		Tiles.MarkDirty(Turn.Pending.DirtyTiles.Array(), Turn.Revision);
	}
	if (Mode == ECustomNavRegionMode::Streaming)
	{
		return AbsorbTiles(Turn);
	}
	if (Turn.PreparationCancellation->IsCancelled())
	{
		return false;
	}
	if (!Turn.Pending.bHasNewGeometry)
	{
		return true;
	}
	check(Turn.Geometry.IsValid());
	return ChunkBounds.Update(
		Turn.Geometry->GetChunks(), Tiles.GetGrid(), *Turn.PreparationCancellation, Turn.Geometry->GetSourceIndex());
}

bool FCustomNavRegionBuild::FindNextTile(FIntPoint& OutCoord) const
{
	return Tiles.FindNextTile(OutCoord);
}

FCustomNavBuildToken FCustomNavRegionBuild::MakeToken(
	const FCustomNavBuildTurn& Turn, const FCustomNavTileOutput& Output)
{
	FCustomNavBuildToken Token;
	Token.Key = Turn.Request.Key;
	Token.DesiredRevision = Turn.Revision;
	Token.RequestId = Turn.BuildId;
	Token.RegionInstanceId = Turn.RegionInstanceId;
	Token.OriginGeneration = Turn.CoordinateFrame;
	Token.TileCoord = Output.Coord;
	Token.GridRevision = Turn.GridRevision;
	Token.TileGeneration = Output.Generation;
	Token.TileRevision = Output.DesiredRevision;
	Token.InputContributors = Output.InputContributors;
	return Token;
}

void FCustomNavRegionBuild::BakeTile(
	const FCustomNavBuildTurn& Turn, const FCustomNavCancellation& Cancellation, FCustomNavTileOutput& Output) const
{
	FTileSources Sources;
	if (FindSources(Turn, Cancellation, Sources, Output))
	{
		BakeSources(Turn, Sources, Cancellation, Output);
	}
}

bool FCustomNavRegionBuild::FindSources(const FCustomNavBuildTurn& Turn, const FCustomNavCancellation& Cancellation,
	FTileSources& OutSources, FCustomNavTileOutput& Output) const
{
	const uint64 StartCycles = FPlatformTime::Cycles64();
	bool bIsFound = true;
	if (Turn.Residency == ECustomNavTileResidency::CallerDriven)
	{
		bIsFound = FindResidentSources(Turn, OutSources, Output);
	}
	else if (Mode == ECustomNavRegionMode::Streaming)
	{
		bIsFound = FindStreamingSources(Turn, Cancellation, OutSources, Output);
	}
	else
	{
		check(Turn.Geometry.IsValid());
		const FCustomNavGeometryLease& Geometry = *Turn.Geometry;
		OutSources = FCustomNavChunkBoundsCache::FindSources(
			Geometry.GetChunks(), Tiles.GetGrid(), Output.Coord, Cancellation, Geometry.GetSourceIndex());
	}
	Output.CollectMs += FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - StartCycles);
	return bIsFound;
}

bool FCustomNavRegionBuild::FindStreamingSources(const FCustomNavBuildTurn& Turn,
	const FCustomNavCancellation& Cancellation, FTileSources& OutSources, FCustomNavTileOutput& Output) const
{
	const FCustomNavBuilderTile& Tile = LoadedTiles.FindChecked(Output.Coord);
	if (Tile.Source == ECustomNavTileInputSource::Registry)
	{
		return FindRegistrySources(Turn, OutSources, Output);
	}
	OutSources = FCustomNavChunkBoundsCache::FindSources(
		Tile.Geometry->GetChunks(), Tiles.GetGrid(), Output.Coord, Cancellation, Tile.Geometry->GetSourceIndex());
	return true;
}

void FCustomNavRegionBuild::BakeSources(const FCustomNavBuildTurn& Turn, const FTileSources& Sources,
	const FCustomNavCancellation& Cancellation, FCustomNavTileOutput& Output) const
{
	const uint64 StartCycles = FPlatformTime::Cycles64();
	const FCustomNavTileGrid& Grid = Tiles.GetGrid();
	const FIntPoint& Coord = Output.Coord;
	FCustomNavBuildSnapshot Snapshot;
	Output.Status = CustomNavigation::BuildSnapshotFromSources(MakeToken(Turn, Output), Grid.MakeSnapshotFrame(Coord),
		Turn.Request.Settings, Sources, Snapshot, Output.Diagnostics, &Cancellation);
	Output.CollectMs += FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - StartCycles);
	if (Output.Status != ECustomNavBuildStatus::Success)
	{
		return;
	}

	Snapshot.Tile = Grid.MakeSnapshotTile(Coord);
	Output.NumInputTriangles = Snapshot.NumTriangles();
	FCustomNavBuildResult Result = FCustomNavRecastBuilder::Build(Snapshot, &Cancellation);
	Output.Status = Result.Status;
	Output.BakeMs = Result.TotalBuildMs;
	Output.bIsBaked = true;
	Output.Diagnostics.Append(Result.Diagnostics);
	if (Result.Status == ECustomNavBuildStatus::Success)
	{
		Output.DetourData = MoveTemp(Result.DetourTileData);
		Output.DebugMesh = Result.Mesh;
	}
}

bool FCustomNavRegionBuild::TryStage(const FCustomNavTileOutputPtr& Output)
{
	return Tiles.TryStage(Output);
}

FCustomNavBuildOutcome FCustomNavRegionBuild::Assemble(const FCustomNavBuildTurn& Turn) const
{
	FCustomNavBuildOutcome Outcome;
	const FCustomNavCancellation& Cancellation = *Turn.PreparationCancellation;
	if (Cancellation.IsCancelled())
	{
		Outcome.Status = ECustomNavBuildStatus::Cancelled;
		return Outcome;
	}
	if (Turn.Residency == ECustomNavTileResidency::CallerDriven)
	{
		return AssembleResident(Turn);
	}
	FCustomNavTileAssemblyInput Input;
	Input.Key = Turn.Request.Key;
	Input.Revision = Turn.Revision;
	Input.Grid = &Tiles.GetGrid();
	Input.Tiles = Tiles.ComposeCandidates();
	// Only unloaded tiles may be missing: every loaded one was baked before the region is assembled.
	ensure(Mode != ECustomNavRegionMode::Streaming || Input.Tiles.Num() == LoadedTiles.Num());

	Outcome.Diagnostics = FCustomNavTiledRegion::GatherDiagnostics(Input.Tiles);
	if (!FCustomNavTiledRegion::HasWalkableTile(Input.Tiles))
	{
		Outcome.Status = FCustomNavTiledRegion::GetEmptyBatchStatus(Input.Tiles);
		return Outcome;
	}
	Outcome.Mesh = FCustomNavTileAssembler::Assemble(Input, Outcome.Diagnostics, &Cancellation);
	if (Cancellation.IsCancelled())
	{
		Outcome.Status = ECustomNavBuildStatus::Cancelled;
		return Outcome;
	}
	Outcome.Status = Outcome.Mesh.IsValid() ? ECustomNavBuildStatus::Success : ECustomNavBuildStatus::BuildFailed;
	return Outcome;
}

void FCustomNavRegionBuild::Commit(const FRevision Revision)
{
	Tiles.Commit(Revision);
}

void FCustomNavRegionBuild::Discard()
{
	Tiles.DiscardBatch();
}

int64 FCustomNavRegionBuild::GetCacheBytes() const
{
	return Tiles.GetCacheBytes();
}

void FCustomNavRegionBuild::Reset(const FCustomNavBuildTurn& Turn)
{
	Mode = Turn.Mode;
	LoadedTiles.Empty();
	Generations.Empty();
	if (Turn.Residency == ECustomNavTileResidency::CallerDriven)
	{
		Tiles.Clear(Turn.Request.WorldBounds, Turn.Request.Settings);
		return;
	}
	if (Mode == ECustomNavRegionMode::Streaming)
	{
		Tiles.ResetUnloaded(Turn.Request.WorldBounds, Turn.Request.Settings);
		return;
	}
	Tiles.Reset(Turn.Request.WorldBounds, Turn.Request.Settings, Turn.Revision);
}

bool FCustomNavRegionBuild::AbsorbTiles(const FCustomNavBuildTurn& Turn)
{
	for (const TPair<FIntPoint, FCustomNavTileTarget>& Pair : Turn.Pending.Tiles)
	{
		ApplyTile(Pair.Key, Pair.Value, Turn.Revision);
	}
	if (Turn.PreparationCancellation->IsCancelled())
	{
		return false;
	}
	return IndexTiles(*Turn.PreparationCancellation);
}

void FCustomNavRegionBuild::ApplyTile(
	const FIntPoint& Coord, const FCustomNavTileTarget& Target, const FRevision Revision)
{
	if (!Target.IsLoaded())
	{
		if (LoadedTiles.Remove(Coord) > 0)
		{
			Tiles.Unload(Coord);
		}
		return;
	}
	const FCustomNavBuilderTile* const Known = LoadedTiles.Find(Coord);
	if (Known != nullptr && Known->Generation == Target.Generation && Known->Source == Target.Source
		&& Known->Geometry == Target.Geometry && Known->InputRevision == Target.InputRevision
		&& Known->DesiredRevision == Target.DesiredRevision)
	{
		return;
	}
	FCustomNavBuilderTile& Tile = LoadedTiles.FindOrAdd(Coord);
	Tile.Generation = Target.Generation;
	Tile.InputRevision = Target.InputRevision;
	Tile.DesiredRevision = Target.DesiredRevision;
	Tile.Source = Target.Source;
	Tile.Geometry = Target.Geometry;
	Tile.bIsIndexed = !Tile.Geometry.IsValid();
	Tiles.MarkDirty({Coord}, Revision);
}

bool FCustomNavRegionBuild::IndexTiles(const FCustomNavCancellation& Cancellation)
{
	for (TPair<FIntPoint, FCustomNavBuilderTile>& Pair : LoadedTiles)
	{
		FCustomNavBuilderTile& Tile = Pair.Value;
		if (Tile.bIsIndexed)
		{
			continue;
		}
		const FCustomNavGeometryLease& Geometry = *Tile.Geometry;
		if (!ChunkBounds.Update(Geometry.GetChunks(), Tiles.GetGrid(), Cancellation, Geometry.GetSourceIndex()))
		{
			return false;
		}
		Tile.bIsIndexed = true;
	}
	return true;
}
