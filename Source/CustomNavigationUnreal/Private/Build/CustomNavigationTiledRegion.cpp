// Created by Stalker7274

#include "Build/CustomNavigationTiledRegion.h"
#include "Query/CustomNavigationDetourMesh.h"

const FName FCustomNavTiledRegion::StageName(TEXT("Tiles"));

void FCustomNavTiledRegion::Reset(
	const FBox& RegionBounds, const FCustomNavBuildSettings& Settings, const FRevision Revision)
{
	ResetGrid(RegionBounds, Settings);
	bHasUnloadedTiles = false;
	MarkDirty(Grid.GetAllTiles(), Revision);
}

void FCustomNavTiledRegion::Clear(const FBox& RegionBounds, const FCustomNavBuildSettings& Settings)
{
	ResetGrid(RegionBounds, Settings);
	bHasUnloadedTiles = false;
}

void FCustomNavTiledRegion::ResetUnloaded(const FBox& RegionBounds, const FCustomNavBuildSettings& Settings)
{
	ResetGrid(RegionBounds, Settings);
	bHasUnloadedTiles = true;
}

void FCustomNavTiledRegion::Unload(const FIntPoint& Coord)
{
	// Frozen batches and running jobs belong to the world subsystem, which never unloads tiles.
	check(bHasUnloadedTiles && !IsFrozen() && !IsRunning(Coord));
	Remove(Coord);
}

void FCustomNavTiledRegion::ResetGrid(const FBox& RegionBounds, const FCustomNavBuildSettings& Settings)
{
	GridDiagnostics = FCustomNavDiagnostics();
	Grid = FCustomNavTileGrid::Make(RegionBounds, Settings, GridDiagnostics);
	Cache.Empty();
	Dirty.Empty();
	DiscardBatch();
}

void FCustomNavTiledRegion::Remove(const FIntPoint& Coord)
{
	Dirty.Remove(Coord);
	Staged.Remove(Coord);
	Cache.Remove(Coord);
	Interrupted.Remove(Coord);
}

void FCustomNavTiledRegion::MarkDirty(const TArray<FIntPoint>& Coords, const FRevision Revision)
{
	Dirty.Reserve(Dirty.Num() + Coords.Num());
	for (const FIntPoint& Coord : Coords)
	{
		Dirty.FindOrAdd(Coord) = Revision;
		// A frozen batch publishes its own revision: this change belongs to the next batch.
		if (Frozen.IsSet())
		{
			continue;
		}
		if (Staged.Remove(Coord) > 0 || IsRunning(Coord))
		{
			Interrupted.Add(Coord);
		}
	}
}

void FCustomNavTiledRegion::MarkCollectionInterrupted(const FIntPoint& Coord)
{
	check(Dirty.Contains(Coord));
	Interrupted.Add(Coord);
}

bool FCustomNavTiledRegion::FindNextTile(FIntPoint& OutCoord) const
{
	bool bIsFound = false;
	for (const FIntPoint& Coord : GetUnbuiltTiles())
	{
		if (IsRunning(Coord) || (bIsFound && !IsBetterNextTile(Coord, OutCoord)))
		{
			continue;
		}
		OutCoord = Coord;
		bIsFound = true;
	}
	return bIsFound;
}

bool FCustomNavTiledRegion::IsBetterNextTile(const FIntPoint& Coord, const FIntPoint& Best) const
{
	const bool bIsInterrupted = Interrupted.Contains(Coord);
	if (bIsInterrupted != Interrupted.Contains(Best))
	{
		return !bIsInterrupted;
	}
	return Dirty.FindChecked(Coord) < Dirty.FindChecked(Best);
}

bool FCustomNavTiledRegion::HasTilesToBake() const
{
	if (Frozen.IsSet())
	{
		return Frozen->Inputs.Num() > 0;
	}
	FIntPoint Coord;
	return FindNextTile(Coord);
}

bool FCustomNavTiledRegion::HasUntriedTile() const
{
	for (const FIntPoint& Coord : GetUnbuiltTiles())
	{
		if (!Interrupted.Contains(Coord))
		{
			return true;
		}
	}
	return false;
}

TArray<FIntPoint> FCustomNavTiledRegion::GetUnbuiltTiles() const
{
	TArray<FIntPoint> Coords;
	Coords.Reserve(Dirty.Num());
	for (const FIntPoint& Coord : GetDirtyTiles())
	{
		if (!Staged.Contains(Coord))
		{
			Coords.Add(Coord);
		}
	}
	return Coords;
}

bool FCustomNavTiledRegion::IsCurrent(const FIntPoint& Coord, const FRevision Revision) const
{
	if (Frozen.IsSet())
	{
		return Revision == Frozen->Revision;
	}
	const FRevision* const ChangedAt = Dirty.Find(Coord);
	return ChangedAt != nullptr && *ChangedAt <= Revision;
}

TArray<FIntPoint> FCustomNavTiledRegion::GetDirtyTiles() const
{
	TArray<FIntPoint> Coords;
	Coords.Reserve(Dirty.Num());
	for (const FIntPoint& Coord : Grid.GetAllTiles())
	{
		if (Dirty.Contains(Coord))
		{
			Coords.Add(Coord);
		}
	}
	return Coords;
}

void FCustomNavTiledRegion::Freeze(FCustomNavFrozenTileBatch&& Batch)
{
	check(!Frozen.IsSet());
	FCustomNavFrozenTileBatch& FrozenBatch = Frozen.Emplace();
	FrozenBatch.Revision = Batch.Revision;
	FrozenBatch.CollectTime = Batch.CollectTime;
	FrozenBatch.Inputs.Reserve(Batch.Inputs.Num());
	for (FCustomNavTileInput& Input : Batch.Inputs)
	{
		check(Input.Output.IsValid());
		if (Input.Output->Status == ECustomNavBuildStatus::NoGeometry)
		{
			Stage(Input.Output);
			continue;
		}
		FrozenBatch.Inputs.Add(MoveTemp(Input));
	}
}

void FCustomNavTiledRegion::RejectFreezeBudget(uint64 BudgetBytes)
{
	RejectedFreezeBudget = BudgetBytes;
	RejectedFreezeTileCount = Dirty.Num() - Staged.Num();
}

bool FCustomNavTiledRegion::CanFreezeWithinBudget(uint64 BudgetBytes) const
{
	const int32 UnbuiltTileCount = Dirty.Num() - Staged.Num();
	return BudgetBytes > 0 && (BudgetBytes > RejectedFreezeBudget || UnbuiltTileCount < RejectedFreezeTileCount);
}

bool FCustomNavTiledRegion::TakeFrozenInput(FCustomNavTileInput& OutInput)
{
	check(Frozen.IsSet());
	if (Frozen->Inputs.IsEmpty())
	{
		return false;
	}
	OutInput = Frozen->Inputs.Pop(EAllowShrinking::No);
	return true;
}

FCustomNavTiledRegion::FRevision FCustomNavTiledRegion::GetBatchRevision(const FRevision DesiredRevision) const
{
	return Frozen.IsSet() ? Frozen->Revision : DesiredRevision;
}

double FCustomNavTiledRegion::GetFreezeTime() const
{
	check(Frozen.IsSet());
	return Frozen->CollectTime;
}

void FCustomNavTiledRegion::Stage(const FCustomNavTileOutputPtr& Output)
{
	check(Output.IsValid());
	check(Dirty.Contains(Output->Coord));
	Staged.Add(Output->Coord, Output);
	if (Output->bIsBaked)
	{
		++TilesBaked;
	}
}

bool FCustomNavTiledRegion::TryStage(const FCustomNavTileOutputPtr& Output)
{
	constexpr int64 MaxPayloadBytes = static_cast<int64>(FCustomNavDetourMesh::MaxTileDataBytes) * 2;
	int64 CandidateBytes = Output->DetourData.Num();
	int64 CandidatePayloadBytes = GetOutputBytes(Output);
	for (const TPair<FIntPoint, FCustomNavTileOutputPtr>& Pair : Staged)
	{
		if (Pair.Key != Output->Coord)
		{
			CandidateBytes += Pair.Value->DetourData.Num();
			CandidatePayloadBytes += GetOutputBytes(Pair.Value);
		}
	}
	// Dirty cache entries are replaced before publication.
	for (const TPair<FIntPoint, FCustomNavTileOutputPtr>& Pair : Cache)
	{
		if (Pair.Key != Output->Coord && !Dirty.Contains(Pair.Key) && !Staged.Contains(Pair.Key))
		{
			CandidateBytes += Pair.Value->DetourData.Num();
			CandidatePayloadBytes += GetOutputBytes(Pair.Value);
		}
	}
	if (CandidateBytes > FCustomNavDetourMesh::MaxTileDataBytes || CandidatePayloadBytes > MaxPayloadBytes)
	{
		return false;
	}
	Stage(Output);
	return true;
}

void FCustomNavTiledRegion::DiscardBatch()
{
	Staged.Empty();
	Interrupted.Empty();
	Frozen.Reset();
	RejectedFreezeBudget = 0;
	RejectedFreezeTileCount = 0;
}

TArray<FCustomNavTileCandidate> FCustomNavTiledRegion::ComposeCandidates() const
{
	return ComposeCandidates(Grid.GetAllTiles());
}

TArray<FCustomNavTileCandidate> FCustomNavTiledRegion::ComposeCandidates(const TArray<FIntPoint>& Coords) const
{
	TArray<FCustomNavTileCandidate> Candidates;
	Candidates.Reserve(Coords.Num());
	for (const FIntPoint& Coord : Coords)
	{
		const FCustomNavTileOutputPtr* const StagedOutput = Staged.Find(Coord);
		const FCustomNavTileOutputPtr* const CachedOutput = Cache.Find(Coord);
		// Every tile is dirty until its first result is staged, so a complete batch covers the whole grid, or every
		// loaded tile when the others are unloaded.
		if (StagedOutput == nullptr && CachedOutput == nullptr)
		{
			ensure(bHasUnloadedTiles);
			continue;
		}
		FCustomNavTileCandidate& Candidate = Candidates.AddDefaulted_GetRef();
		Candidate.Output = StagedOutput != nullptr ? *StagedOutput : *CachedOutput;
		Candidate.bIsRebuilt = StagedOutput != nullptr;
	}
	return Candidates;
}

void FCustomNavTiledRegion::Commit(const FRevision Revision)
{
	for (const TPair<FIntPoint, FCustomNavTileOutputPtr>& Pair : Staged)
	{
		Cache.Add(Pair.Key, Pair.Value);
	}
	for (TMap<FIntPoint, FRevision>::TIterator It(Dirty); It; ++It)
	{
		if (It.Value() <= Revision)
		{
			It.RemoveCurrent();
		}
	}
	DiscardBatch();
}

void FCustomNavTiledRegion::SetRunning(const TSharedPtr<FCustomNavTileOutput, ESPMode::ThreadSafe>& Output)
{
	check(Output.IsValid());
	Running = Output;
}

TSharedPtr<FCustomNavTileOutput, ESPMode::ThreadSafe> FCustomNavTiledRegion::TakeRunning()
{
	return MoveTemp(Running);
}

bool FCustomNavTiledRegion::IsRunning(const FIntPoint& Coord) const
{
	return Running.IsValid() && Running->Coord == Coord;
}

int64 FCustomNavTiledRegion::GetCacheBytes() const
{
	int64 Bytes = 0;
	for (const TPair<FIntPoint, FCustomNavTileOutputPtr>& Pair : Cache)
	{
		Bytes += GetOutputBytes(Pair.Value);
	}
	for (const TPair<FIntPoint, FCustomNavTileOutputPtr>& Pair : Staged)
	{
		Bytes += GetOutputBytes(Pair.Value);
	}
	return Bytes;
}

int64 FCustomNavTiledRegion::GetOutputBytes(const FCustomNavTileOutputPtr& Output)
{
	const int64 DataBytes = static_cast<int64>(Output->DetourData.GetAllocatedSize());
	const int64 DebugBytes =
		Output->DebugMesh.IsValid() ? static_cast<int64>(Output->DebugMesh->GetAllocatedSize()) : 0;
	return DataBytes + DebugBytes + static_cast<int64>(Output->InputContributors.GetAllocatedSize());
}

bool FCustomNavTiledRegion::IsEmptyStatus(const ECustomNavBuildStatus Status)
{
	return Status == ECustomNavBuildStatus::NoGeometry || Status == ECustomNavBuildStatus::NoWalkableSurface;
}

bool FCustomNavTiledRegion::HasWalkableTile(const TArray<FCustomNavTileCandidate>& Candidates)
{
	for (const FCustomNavTileCandidate& Candidate : Candidates)
	{
		if (!Candidate.Output->IsEmpty())
		{
			return true;
		}
	}
	return false;
}

bool FCustomNavTiledRegion::IsDynamicUnsupported(const TArray<FCustomNavTileCandidate>& Candidates)
{
	for (const FCustomNavTileCandidate& Candidate : Candidates)
	{
		if (Candidate.Output->bIsDynamicUnsupported)
		{
			return true;
		}
	}
	return false;
}

ECustomNavBuildStatus FCustomNavTiledRegion::GetEmptyBatchStatus(const TArray<FCustomNavTileCandidate>& Candidates)
{
	for (const FCustomNavTileCandidate& Candidate : Candidates)
	{
		if (Candidate.Output->Status == ECustomNavBuildStatus::NoWalkableSurface)
		{
			return ECustomNavBuildStatus::NoWalkableSurface;
		}
	}
	return ECustomNavBuildStatus::NoGeometry;
}

FCustomNavDiagnostics FCustomNavTiledRegion::GatherDiagnostics(const TArray<FCustomNavTileCandidate>& Candidates)
{
	FCustomNavDiagnostics Diagnostics;
	for (const FCustomNavTileCandidate& Candidate : Candidates)
	{
		if (Candidate.bIsRebuilt)
		{
			Diagnostics.Append(Candidate.Output->Diagnostics);
		}
	}
	return Diagnostics;
}
