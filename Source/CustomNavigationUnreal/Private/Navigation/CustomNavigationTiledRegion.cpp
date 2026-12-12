// Created by Stalker7274

#include "Navigation/CustomNavigationTiledRegion.h"

const FName FCustomNavTiledRegion::StageName(TEXT("Tiles"));

void FCustomNavTiledRegion::Reset(
	const FBox& RegionBounds, const FCustomNavBuildSettings& Settings, const FRevision Revision)
{
	GridDiagnostics = FCustomNavDiagnostics();
	Grid = FCustomNavTileGrid::Make(RegionBounds, Settings, GridDiagnostics);
	Staged.Empty();
	Cache.Empty();
	Dirty.Empty();
	MarkDirty(Grid.GetAllTiles(), Revision);
}

void FCustomNavTiledRegion::MarkDirty(const TArray<FIntPoint>& Coords, const FRevision Revision)
{
	Dirty.Reserve(Dirty.Num() + Coords.Num());
	for (const FIntPoint& Coord : Coords)
	{
		Dirty.FindOrAdd(Coord) = Revision;
		Staged.Remove(Coord);
	}
}

bool FCustomNavTiledRegion::FindNextTile(FIntPoint& OutCoord) const
{
	for (const FIntPoint& Coord : GetDirtyTiles())
	{
		if (!Staged.Contains(Coord) && !IsRunning(Coord))
		{
			OutCoord = Coord;
			return true;
		}
	}
	return false;
}

bool FCustomNavTiledRegion::IsCurrent(const FIntPoint& Coord, const FRevision Revision) const
{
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

void FCustomNavTiledRegion::DiscardStaged()
{
	Staged.Empty();
}

TArray<FCustomNavTileCandidate> FCustomNavTiledRegion::ComposeCandidates() const
{
	const TArray<FIntPoint> Coords = Grid.GetAllTiles();
	TArray<FCustomNavTileCandidate> Candidates;
	Candidates.Reserve(Coords.Num());
	for (const FIntPoint& Coord : Coords)
	{
		const FCustomNavTileOutputPtr* const StagedOutput = Staged.Find(Coord);
		const FCustomNavTileOutputPtr* const CachedOutput = Cache.Find(Coord);
		// Every tile is dirty until its first result is staged, so a complete batch covers the whole grid.
		if (!ensure(StagedOutput != nullptr || CachedOutput != nullptr))
		{
			continue;
		}
		FCustomNavTileCandidate& Candidate = Candidates.AddDefaulted_GetRef();
		Candidate.Output = StagedOutput != nullptr ? *StagedOutput : *CachedOutput;
		Candidate.bIsRebuilt = StagedOutput != nullptr;
	}
	return Candidates;
}

void FCustomNavTiledRegion::Commit()
{
	for (const TPair<FIntPoint, FCustomNavTileOutputPtr>& Pair : Staged)
	{
		Cache.Add(Pair.Key, Pair.Value);
	}
	Staged.Empty();
	Dirty.Empty();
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
	return DataBytes + DebugBytes;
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
