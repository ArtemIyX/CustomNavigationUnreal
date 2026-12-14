// Created by Stalker7274

#include "Runtime/CustomNavigationRegionBuild.h"
#include "Build/CustomNavigationRecastBuilder.h"
#include "Build/CustomNavigationSnapshot.h"
#include "Build/CustomNavigationTileAssembler.h"
#include "Data/Struct/CustomNavigationBuildOutcome.h"
#include "Data/Struct/CustomNavigationBuildTurn.h"
#include "Data/Struct/CustomNavigationSnapshotTile.h"
#include "Data/Struct/CustomNavigationTileAssemblyInput.h"
#include "Runtime/CustomNavigationChunkBounds.h"
#include "HAL/PlatformTime.h"

void FCustomNavRegionBuild::Absorb(const FCustomNavBuildTurn& Turn)
{
	if (Turn.Pending.bHasNewGeometry)
	{
		check(Turn.Geometry.IsValid());
		ChunkBounds = FCustomNavChunkBounds::ComputeAll(Turn.Geometry->GetChunks());
	}
	if (Turn.Pending.bIsReset)
	{
		Tiles.Reset(Turn.Request.WorldBounds, Turn.Request.Settings, Turn.Revision);
		return;
	}
	Tiles.MarkDirty(Turn.Pending.DirtyTiles.Array(), Turn.Revision);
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

	const uint64 StartCycles = FPlatformTime::Cycles64();
	const FCustomNavTileGrid& Grid = Tiles.GetGrid();
	FCustomNavBuildSnapshot Snapshot;
	Output->Status = CustomNavigation::BuildSnapshotFromSources(MakeToken(Turn, Coord), Grid.MakeSnapshotFrame(Coord),
		Turn.Request.Settings, FindChunks(Turn, Coord), Snapshot, Output->Diagnostics);
	Output->CollectMs = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - StartCycles);
	if (Output->Status != ECustomNavBuildStatus::Success)
	{
		return Output;
	}

	Snapshot.Tile = Grid.MakeSnapshotTile(Coord);
	Output->NumInputTriangles = Snapshot.NumTriangles();
	FCustomNavBuildResult Result = FCustomNavRecastBuilder::Build(Snapshot, &Cancellation);
	Output->Status = Result.Status;
	Output->BakeMs = Result.TotalBuildMs;
	Output->bIsBaked = true;
	Output->Diagnostics.Append(Result.Diagnostics);
	if (Result.Status == ECustomNavBuildStatus::Success)
	{
		Output->DetourData = MoveTemp(Result.DetourTileData);
		Output->DebugMesh = Result.Mesh;
	}
	return Output;
}

void FCustomNavRegionBuild::Stage(const FCustomNavTileOutputPtr& Output)
{
	Tiles.Stage(Output);
}

FCustomNavBuildOutcome FCustomNavRegionBuild::Assemble(const FCustomNavBuildTurn& Turn) const
{
	FCustomNavTileAssemblyInput Input;
	Input.Key = Turn.Request.Key;
	Input.Revision = Turn.Revision;
	Input.Grid = &Tiles.GetGrid();
	Input.Tiles = Tiles.ComposeCandidates();

	FCustomNavBuildOutcome Outcome;
	Outcome.Diagnostics = FCustomNavTiledRegion::GatherDiagnostics(Input.Tiles);
	if (!FCustomNavTiledRegion::HasWalkableTile(Input.Tiles))
	{
		Outcome.Status = FCustomNavTiledRegion::GetEmptyBatchStatus(Input.Tiles);
		return Outcome;
	}
	Outcome.Mesh = FCustomNavTileAssembler::Assemble(Input, Outcome.Diagnostics);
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

TArray<const FCustomNavGeometryChunk*> FCustomNavRegionBuild::FindChunks(
	const FCustomNavBuildTurn& Turn, const FIntPoint& Coord) const
{
	const TArray<FCustomNavGeometryChunkPtr>& Chunks = Turn.Geometry->GetChunks();
	check(Chunks.Num() == ChunkBounds.Num());
	const FBox ClipBounds = Tiles.GetGrid().GetClipBounds(Coord);
	TArray<const FCustomNavGeometryChunk*> Found;
	Found.Reserve(Chunks.Num());
	for (int32 Index = 0; Index < Chunks.Num(); ++Index)
	{
		if (ChunkBounds[Index].IsValid && ChunkBounds[Index].Intersect(ClipBounds))
		{
			Found.Add(Chunks[Index].Get());
		}
	}
	return Found;
}
