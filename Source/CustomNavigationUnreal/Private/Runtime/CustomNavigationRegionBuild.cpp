// Created by Stalker7274

#include "Runtime/CustomNavigationRegionBuild.h"
#include "Build/CustomNavigationRecastBuilder.h"
#include "Build/CustomNavigationSnapshot.h"
#include "Build/CustomNavigationTileAssembler.h"
#include "Data/Struct/CustomNavigationBuildOutcome.h"
#include "Data/Struct/CustomNavigationBuildTurn.h"
#include "Data/Struct/CustomNavigationSnapshotTile.h"
#include "Data/Struct/CustomNavigationTileAssemblyInput.h"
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
		Generations.Empty();
		Tiles.Reset(Turn.Request.WorldBounds, Turn.Request.Settings, Turn.Revision);
	}
	else if (!Turn.Pending.DirtyTiles.IsEmpty())
	{
		Tiles.MarkDirty(Turn.Pending.DirtyTiles.Array(), Turn.Revision);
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

FCustomNavBuildToken FCustomNavRegionBuild::MakeToken(const FCustomNavBuildTurn& Turn, const FIntPoint& Coord)
{
	FCustomNavBuildToken Token;
	Token.Key = Turn.Request.Key;
	Token.DesiredRevision = Turn.Revision;
	Token.RequestId = Turn.BuildId;
	Token.RegionInstanceId = Turn.RegionInstanceId;
	Token.OriginGeneration = Turn.CoordinateFrame;
	Token.TileCoord = Coord;
	return Token;
}

FCustomNavTileOutputPtr FCustomNavRegionBuild::BakeTile(
	const FCustomNavBuildTurn& Turn, const FIntPoint& Coord, const FCustomNavCancellation& Cancellation) const
{
	const TSharedRef<FCustomNavTileOutput, ESPMode::ThreadSafe> Output =
		MakeShared<FCustomNavTileOutput, ESPMode::ThreadSafe>();
	Output->Coord = Coord;
	Output->SourceRevision = Turn.Revision;
	FTileSources Sources;
	if (FindSources(Turn, Cancellation, Sources, *Output))
	{
		BakeSources(Turn, Sources, Cancellation, *Output);
	}
	return Output;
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
	else
	{
		OutSources = FCustomNavChunkBoundsCache::FindSources(
			Turn.Geometry->GetChunks(), Tiles.GetGrid(), Output.Coord, Cancellation, Turn.Geometry->GetSourceIndex());
	}
	Output.CollectMs = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - StartCycles);
	return bIsFound;
}

void FCustomNavRegionBuild::BakeSources(const FCustomNavBuildTurn& Turn, const FTileSources& Sources,
	const FCustomNavCancellation& Cancellation, FCustomNavTileOutput& Output) const
{
	const uint64 StartCycles = FPlatformTime::Cycles64();
	const FCustomNavTileGrid& Grid = Tiles.GetGrid();
	const FIntPoint& Coord = Output.Coord;
	FCustomNavBuildSnapshot Snapshot;
	Output.Status = CustomNavigation::BuildSnapshotFromSources(MakeToken(Turn, Coord), Grid.MakeSnapshotFrame(Coord),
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
