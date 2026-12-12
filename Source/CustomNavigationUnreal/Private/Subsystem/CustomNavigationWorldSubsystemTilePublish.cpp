// Created by Stalker7274

#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Build/CustomNavigationTileAssembler.h"
#include "Data/Struct/CustomNavigationTileAssemblyInput.h"
#include "Build/CustomNavigationTiledRegion.h"
#include "Data/Struct/CustomNavigationTileOutput.h"
#include "Build/CustomNavigationRecastBuilder.h"
#include "Build/CustomNavigationTileGrid.h"

void UCustomNavigationWorldSubsystem::OnTileBuildCompleted(FRegionRecord& Record, FCustomNavBuildResult&& Result)
{
	const FCustomNavBuildToken Token = Result.Token;
	const bool bIsRunningJob = Record.RunningRequestId == Token.RequestId;
	const TSharedPtr<FCustomNavTileOutput, ESPMode::ThreadSafe> Output =
		bIsRunningJob ? TakeRunningTile(Record) : nullptr;

	// Built for this region record, with its current inputs, in the current world frame, and still part of the batch: it
	// is frozen, or no change has touched the tile since its collection. Edits of other tiles do not matter: they are
	// rebaked on their own.
	const bool bIsCurrent = Output.IsValid() && Token.RegionInstanceId == Record.InstanceId
						 && Token.OriginGeneration == OriginGeneration
						 && Token.InputGeneration == Record.InputGeneration
						 && Record.Tiles->IsCurrent(Token.TileCoord, Token.DesiredRevision);
	if (!bIsCurrent || Result.Status == ECustomNavBuildStatus::Cancelled || DiscardObsoleteFrozenBatch(Record))
	{
		++Record.DiscardedCompletions;
		UE_LOG(LogCustomNavigation, Verbose, TEXT("Discard %s: tile changed or region rebuilt"), *Token.ToString());
		if (Record.bPending)
		{
			EnqueuePending(Record.Key);
		}
		return;
	}

	Output->Status = Result.Status;
	Output->BakeMs = Result.TotalBuildMs;
	Output->bIsBaked = true;
	Output->Diagnostics.Append(Result.Diagnostics);
	if (Result.Status != ECustomNavBuildStatus::Success && !FCustomNavTiledRegion::IsEmptyStatus(Result.Status))
	{
		FailTileBatch(Record, Token.TileCoord, Result.Status, MoveTemp(Output->Diagnostics));
		return;
	}
	if (Result.Status == ECustomNavBuildStatus::Success)
	{
		Output->DetourData = MoveTemp(Result.DetourTileData);
		Output->DebugMesh = Result.Mesh;
	}
	Record.Tiles->Stage(Output);
	AdvanceTiles(Record);
}

TSharedPtr<FCustomNavTileOutput, ESPMode::ThreadSafe> UCustomNavigationWorldSubsystem::TakeRunningTile(
	FRegionRecord& Record)
{
	Record.RunningRequestId = 0;
	Record.RunningCancellation.Reset();
	Record.RunningCollectDiagnostics = FCustomNavDiagnostics();
	Record.bRunningProtected = false;
	Record.bRunningDynamicUnsupported = false;
	if (!Record.Tiles.IsValid())
	{
		return nullptr;
	}
	return Record.Tiles->TakeRunning();
}

void UCustomNavigationWorldSubsystem::AdvanceTiles(FRegionRecord& Record)
{
	if (Record.Tiles->HasTilesToBake())
	{
		// Collected on a later scheduler pass: one tile collection per region and pass keeps the game-thread cost of a
		// batch spread over frames instead of collecting the whole region at once.
		Record.bPending = true;
		EnqueuePending(Record.Key);
		return;
	}
	PublishTiles(Record);
}

void UCustomNavigationWorldSubsystem::PublishTiles(FRegionRecord& Record)
{
	if (DiscardObsoleteFrozenBatch(Record))
	{
		return;
	}

	FCustomNavTiledRegion& Tiles = *Record.Tiles;
	FCustomNavTileAssemblyInput Input;
	Input.Key = Record.Key;
	Input.Revision = Tiles.GetBatchRevision(Record.DesiredRevision);
	Input.Grid = &Tiles.GetGrid();
	Input.Tiles = Tiles.ComposeCandidates();
	FCustomNavDiagnostics Diagnostics = FCustomNavTiledRegion::GatherDiagnostics(Input.Tiles);
	// Every tile has a result for the batch's revision. Unless the batch was frozen that is the desired one, and a queued
	// pass would only assemble the same mesh again.
	Record.bPending = false;
	RequeueLaterChanges(Record);

	if (!FCustomNavTiledRegion::HasWalkableTile(Input.Tiles))
	{
		if (Input.Revision != Record.DesiredRevision)
		{
			Record.OldestUnpublishedChangeTime = Tiles.GetFreezeTime();
		}
		Tiles.Commit(Input.Revision);
		Record.Published.Reset();
		Record.PublishedRevision = 0;
		Record.bPublishedDynamicUnsupported = false;
		FinishWithoutWorker(
			Record, FCustomNavTiledRegion::GetEmptyBatchStatus(Input.Tiles), MoveTemp(Diagnostics), Input.Revision);
		return;
	}
	const FCustomNavRegionMeshPtr Mesh = FCustomNavTileAssembler::Assemble(Input, Diagnostics);
	if (!Mesh.IsValid())
	{
		// The cache still holds the last published tiles, and the dirty tiles stay dirty for a retry.
		Tiles.DiscardBatch();
		FinishWithoutWorker(Record, ECustomNavBuildStatus::BuildFailed, MoveTemp(Diagnostics));
		return;
	}
	Record.bPublishedDynamicUnsupported = FCustomNavTiledRegion::IsDynamicUnsupported(Input.Tiles);
	PublishTileMesh(Record, Mesh, MoveTemp(Diagnostics));
}

void UCustomNavigationWorldSubsystem::PublishTileMesh(
	FRegionRecord& Record, const FCustomNavRegionMeshPtr& Mesh, FCustomNavDiagnostics&& Diagnostics)
{
	check(Mesh.IsValid());
	Record.OldestUnpublishedChangeTime.Reset();
	if (Mesh->Revision != Record.DesiredRevision)
	{
		Diagnostics.Warning(ECustomNavDiagnosticCode::PublishedUnderChurn, FCustomNavTiledRegion::StageName,
			FString::Printf(
				TEXT(
					"Tiles kept changing for over %.2f s; published revision %llu as stale while revision %llu is pending"),
				Policy.MaxLatencySeconds, Mesh->Revision, Record.DesiredRevision));
		// Everything changed after the batch was frozen is still missing from the mesh.
		Record.OldestUnpublishedChangeTime = Record.Tiles->GetFreezeTime();
	}
	Record.Tiles->Commit(Mesh->Revision);
	Record.Published = Mesh;
	Record.PublishedRevision = Mesh->Revision;
	Record.LastOutcome = ECustomNavBuildStatus::Success;
	Record.LastOutcomeRevision = Mesh->Revision;
	Record.LastDiagnostics = MoveTemp(Diagnostics);

	const double* const AssemblyMs = Mesh->StageTimingsMs.Find(FCustomNavTileAssembler::StageName);
	UE_LOG(LogCustomNavigation, Log,
		TEXT("Built tiled region %s rev %llu: %d of %d tiles rebuilt, %d polys, assembled in %.2f ms"),
		*Record.Key.ToString(), Mesh->Revision, Mesh->NumRebuiltTiles(), Mesh->Tiles.Num(), Mesh->NumPolygons(),
		AssemblyMs != nullptr ? *AssemblyMs : 0.0);

	const FCustomNavRegionKey Key = Record.Key;
	const FCustomNavRegionStatus Status = MakeStatus(Record);
	OnRegionBuildFinished.Broadcast(Key, Status);
	if (PendingQueue.Num() > 0)
	{
		EnsureTicker();
	}
}

bool UCustomNavigationWorldSubsystem::DiscardObsoleteFrozenBatch(FRegionRecord& Record)
{
	FCustomNavTiledRegion& Tiles = *Record.Tiles;
	if (Policy.bPublishStaleUnderChurn || Tiles.GetBatchRevision(Record.DesiredRevision) == Record.DesiredRevision)
	{
		return false;
	}
	RequeueLaterChanges(Record);
	Tiles.DiscardBatch();
	return true;
}

void UCustomNavigationWorldSubsystem::RequeueLaterChanges(FRegionRecord& Record)
{
	if (Record.Tiles->GetBatchRevision(Record.DesiredRevision) == Record.DesiredRevision)
	{
		return;
	}
	// Launching a tile of the frozen batch cleared the flag these changes had set.
	Record.bPending = true;
	EnqueuePending(Record.Key);
}

void UCustomNavigationWorldSubsystem::FailTileBatch(FRegionRecord& Record, const FIntPoint& Coord,
	const ECustomNavBuildStatus Status, FCustomNavDiagnostics&& Diagnostics)
{
	const FCustomNavDiagnostic* const FirstError = Diagnostics.FirstError();
	const FString FailedStage = FirstError != nullptr ? FirstError->Stage.ToString() : FString(TEXT("unknown"));
	Diagnostics.Error(ECustomNavDiagnosticCode::TileBuildFailed, FCustomNavTiledRegion::StageName,
		FString::Printf(TEXT("Tile (%d, %d) failed with %s at stage %s; the batch is discarded"), Coord.X, Coord.Y,
			*UEnum::GetValueAsString(Status), *FailedStage));
	if (Record.Tiles.IsValid())
	{
		RequeueLaterChanges(Record);
		Record.Tiles->DiscardBatch();
	}
	FinishWithoutWorker(Record, Status, MoveTemp(Diagnostics));
}
