// Created by Stalker7274

#include "Data/Struct/CustomNavigationTileState.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "Misc/ScopeLock.h"

bool FCustomNavRuntimeState::GetTileState(const FCustomNavTileKey& Key, FCustomNavTileState& OutState) const
{
	OutState = FCustomNavTileState();
	FCustomNavRegionMeshPtr Mesh;
	{
		const FScopeLock ScopeLock(&Lock);
		const FCustomNavRuntimeRegion* const Region = Regions.Find(Key.Region);
		if (Region == nullptr || Region->CoordinateFrame != Key.CoordinateFrame
			|| Region->GridRevision != Key.GridRevision || Region->Mode != ECustomNavRegionMode::Streaming
			|| !Region->Grid.Contains(Key.Coord))
		{
			return false;
		}
		const FCustomNavTileContribution& Contribution = Region->GeometryRegistry.Get(Key.Coord);
		OutState.Geometry = Contribution.State;
		OutState.InputRevision = Contribution.Revision;
		const FCustomNavTileSlot* const Slot = Region->TileSlots.Find(Key.Coord);
		if (Slot == nullptr || !Slot->Target.IsLoaded())
		{
			return true;
		}
		OutState.Generation = Slot->Target.Generation;
		OutState.MissingInput = FindMissingInput(*Region, Key.Coord);
		if (!Region->IsSettled() || !OutState.MissingInput.IsEmpty())
		{
			OutState.Query = ECustomNavTileQueryState::Pending;
			return true;
		}
		Mesh = Region->Outcome.Mesh;
	}
	const FCustomNavTileInfo* const Info = Mesh.IsValid() ? Mesh->FindTile(Key.Coord) : nullptr;
	const bool bIsWalkable = Info != nullptr && Info->NumPolygons > 0;
	OutState.Query = bIsWalkable ? ECustomNavTileQueryState::ResidentMesh : ECustomNavTileQueryState::ResidentEmpty;
	return true;
}

TArray<FIntPoint> FCustomNavRuntimeState::FindMissingInput(
	const FCustomNavRuntimeRegion& Region, const FIntPoint& Coord)
{
	const FCustomNavTileSlot* const Slot = Region.TileSlots.Find(Coord);
	if (Slot == nullptr || !Slot->Target.IsReadingRegistry())
	{
		return TArray<FIntPoint>();
	}
	return Region.GeometryRegistry.FindMissingTiles(Region.Grid, Coord);
}

void FCustomNavRuntimeState::FinishTile(const FCustomNavRuntimeRegion& Region, const FRequestId Id,
	const ECustomNavBuildStatus Status, const FCustomNavDiagnostics& Diagnostics, const FRevision Revision)
{
	const bool bIsWithdrawn = Status == ECustomNavBuildStatus::Superseded || Status == ECustomNavBuildStatus::Cancelled;
	const FCustomNavBuildRecord* const Record = Builds.Find(Id);
	check(Record != nullptr);
	const FIntPoint Coord = Record->Tile.Coord;
	const TArray<FIntPoint> MissingInput = bIsWithdrawn ? TArray<FIntPoint>() : FindMissingInput(Region, Coord);
	if (MissingInput.IsEmpty())
	{
		Builds.Finish(Id, Status, Diagnostics, Revision);
		return;
	}
	FCustomNavDiagnostics MissingDiagnostics;
	for (const FIntPoint& MissingCoord : MissingInput)
	{
		FCustomNavRegionBuild::AddMissingInput(Coord, MissingCoord, MissingDiagnostics);
	}
	Builds.Finish(Id, ECustomNavBuildStatus::MissingInput, MissingDiagnostics, UnpublishedRevision);
}
