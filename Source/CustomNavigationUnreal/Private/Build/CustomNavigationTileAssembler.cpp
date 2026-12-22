// Created by Stalker7274

#include "Build/CustomNavigationTileAssembler.h"
#include "Data/Struct/CustomNavigationCancellation.h"
#include "Data/Struct/CustomNavigationTileAssemblyInput.h"
#include "Data/Struct/CustomNavigationTileCandidate.h"
#include "Data/Struct/CustomNavigationTileOutput.h"
#include "Build/CustomNavigationDetourMeshBuilder.h"
#include "Build/CustomNavigationSnapshot.h"
#include "Build/CustomNavigationTileGrid.h"
#include "HAL/PlatformTime.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourAlloc.h"
#include "Detour/DetourNavMesh.h"
THIRD_PARTY_INCLUDES_END

using namespace CustomNavRecast;

const FName FCustomNavTileAssembler::StageName(TEXT("TileAssembly"));
const FName FCustomNavTileAssembler::CollectStageName(TEXT("TileCollect"));

FCustomNavRegionMeshPtr FCustomNavTileAssembler::Assemble(
	const FCustomNavTileAssemblyInput& Input, FCustomNavDiagnostics& Diagnostics,
	const FCustomNavCancellation* Cancellation)
{
	check(Input.Grid != nullptr);
	check(Input.Grid->IsValid());
	if (IsCancelled(Cancellation))
	{
		return nullptr;
	}
	const double StartSeconds = FPlatformTime::Seconds();
	TArray<int32, TInlineAllocator<FCustomNavTileGrid::MaxTiles>> TileSizes;
	TileSizes.Reserve(Input.Tiles.Num());
	for (const FCustomNavTileCandidate& Candidate : Input.Tiles)
	{
		check(Candidate.Output.IsValid());
		TileSizes.Add(Candidate.Output->DetourData.Num());
	}
	int32 DataSize = 0;
	if (!FCustomNavDetourMesh::TryCalculateTileDataBytes(TileSizes, DataSize))
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::TileAssemblyFailed, StageName,
			FString::Printf(
				TEXT("Combined Detour tile data exceeds the %d byte limit"), FCustomNavDetourMesh::MaxTileDataBytes));
		return nullptr;
	}

	FCustomNavDetourMesh::FNavMeshPtr NavMesh = InitNavMesh(*Input.Grid, Diagnostics);
	if (!NavMesh.IsValid())
	{
		return nullptr;
	}
	if (!AddTiles(*NavMesh, Input.Tiles, Diagnostics, Cancellation) || IsCancelled(Cancellation))
	{
		return nullptr;
	}

	const TSharedRef<FCustomNavRegionMesh, ESPMode::ThreadSafe> Mesh =
		MakeShared<FCustomNavRegionMesh, ESPMode::ThreadSafe>();
	Mesh->Key = Input.Key;
	Mesh->Revision = Input.Revision;
	Mesh->WorldBounds = Input.Grid->GetRegionBounds();
	Mesh->TileGridSize = FIntPoint(Input.Grid->NumTilesX(), Input.Grid->NumTilesY());
	Mesh->TileSize = Input.Grid->GetTileWorldSize();
	ReserveMesh(Input, *Mesh);
	for (const FCustomNavTileCandidate& Candidate : Input.Tiles)
	{
		if (IsCancelled(Cancellation))
		{
			return nullptr;
		}
		if (Candidate.Output->DebugMesh.IsValid()
			&& !AppendDebugMesh(*Candidate.Output->DebugMesh, *Mesh, Cancellation))
		{
			return nullptr;
		}
		AppendTileInfo(Candidate, *Input.Grid, *Mesh);
		AppendTimings(Candidate, *Mesh);
	}
	if (IsCancelled(Cancellation))
	{
		return nullptr;
	}
	Mesh->DetourMesh = MakeShared<FCustomNavDetourMesh, ESPMode::ThreadSafe>(
		MoveTemp(NavMesh), Input.Grid->GetRegionBounds().GetCenter(), DataSize);
	Mesh->StageTimingsMs.Add(StageName, (FPlatformTime::Seconds() - StartSeconds) * MillisecondsPerSecond);
	return Mesh;
}

FCustomNavDetourMesh::FNavMeshPtr FCustomNavTileAssembler::InitNavMesh(
	const FCustomNavTileGrid& Grid, FCustomNavDiagnostics& Diagnostics)
{
	FCustomNavDetourMesh::FNavMeshPtr NavMesh(dtAllocNavMesh());
	if (!NavMesh.IsValid())
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::AllocationFailed, StageName, TEXT("dtAllocNavMesh failed"));
		return nullptr;
	}
	// Tile (0, 0) starts at the region minimum, in the frame centred on the region that every tile was built in.
	const FBox& RegionBounds = Grid.GetRegionBounds();
	const FVector3f Origin = CustomNavigation::WorldToRecast(RegionBounds.Min, RegionBounds.GetCenter());
	dtNavMeshParams Params{};
	Params.orig[0] = Origin.X;
	Params.orig[1] = Origin.Y;
	Params.orig[2] = Origin.Z;
	Params.tileWidth = static_cast<float>(Grid.GetTileWorldSize());
	Params.tileHeight = static_cast<float>(Grid.GetTileWorldSize());
	Params.maxTiles = Grid.NumTiles();
	Params.maxPolys = Grid.GetMaxPolysPerTile();
	const dtStatus Status = NavMesh->init(&Params);
	if (dtStatusFailed(Status))
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::TileAssemblyFailed, StageName,
			FString::Printf(TEXT("dtNavMesh::init failed for %d tiles of up to %d polygons (Detour status 0x%08x)"),
				Params.maxTiles, Params.maxPolys, static_cast<uint32>(Status)));
		return nullptr;
	}
	return NavMesh;
}

bool FCustomNavTileAssembler::AddTiles(
	dtNavMesh& NavMesh, TConstArrayView<FCustomNavTileCandidate> Tiles, FCustomNavDiagnostics& Diagnostics,
	const FCustomNavCancellation* Cancellation)
{
	for (const FCustomNavTileCandidate& Candidate : Tiles)
	{
		if (IsCancelled(Cancellation)
			|| (!Candidate.Output->IsEmpty() && !AddTile(NavMesh, *Candidate.Output, Diagnostics)))
		{
			return false;
		}
	}
	return true;
}

bool FCustomNavTileAssembler::AddTile(
	dtNavMesh& NavMesh, const FCustomNavTileOutput& Tile, FCustomNavDiagnostics& Diagnostics)
{
	if (!ValidateHeader(Tile, Diagnostics))
	{
		return false;
	}
	const int32 Size = Tile.DetourData.Num();
	FTileDataPtr Data(static_cast<uint8*>(dtAlloc(static_cast<size_t>(Size), DT_ALLOC_PERM)));
	if (!Data.IsValid())
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::AllocationFailed, StageName,
			FString::Printf(TEXT("Tile (%d, %d): dtAlloc of %d bytes failed"), Tile.Coord.X, Tile.Coord.Y, Size));
		return false;
	}
	FMemory::Memcpy(Data.Get(), Tile.DetourData.GetData(), Size);
	const dtStatus Status = NavMesh.addTile(Data.Get(), Size, DT_TILE_FREE_DATA, 0, nullptr);
	if (dtStatusFailed(Status))
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::TileAssemblyFailed, StageName,
			FString::Printf(TEXT("Tile (%d, %d): dtNavMesh::addTile failed (Detour status 0x%08x)"), Tile.Coord.X,
				Tile.Coord.Y, static_cast<uint32>(Status)));
		return false;
	}
	// Installed with DT_TILE_FREE_DATA: the navmesh frees the copy from now on.
	static_cast<void>(Data.Release());
	if (dtStatusDetail(Status, DT_BUFFER_TOO_SMALL))
	{
		Diagnostics.Warning(ECustomNavDiagnosticCode::TileLinksMissing, StageName,
			FString::Printf(TEXT("Tile (%d, %d): not enough links for every connection to its neighbours; routes may "
								 "avoid some crossings"),
				Tile.Coord.X, Tile.Coord.Y));
	}
	return true;
}

bool FCustomNavTileAssembler::ValidateHeader(const FCustomNavTileOutput& Tile, FCustomNavDiagnostics& Diagnostics)
{
	dtMeshHeader Header;
	if (Tile.DetourData.Num() < static_cast<int32>(sizeof(Header)))
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::TileAssemblyFailed, StageName,
			FString::Printf(TEXT("Tile (%d, %d): %d bytes of Detour data hold no tile header"), Tile.Coord.X,
				Tile.Coord.Y, Tile.DetourData.Num()));
		return false;
	}
	// The data is a byte array without alignment guarantees, so the header is copied out instead of cast.
	FMemory::Memcpy(&Header, Tile.DetourData.GetData(), sizeof(Header));
	if (Header.x == Tile.Coord.X && Header.y == Tile.Coord.Y && Header.layer == FCustomNavDetourMeshBuilder::TileLayer)
	{
		return true;
	}
	Diagnostics.Error(ECustomNavDiagnosticCode::TileAssemblyFailed, StageName,
		FString::Printf(TEXT("Tile (%d, %d): Detour data was baked for tile (%d, %d) layer %d"), Tile.Coord.X,
			Tile.Coord.Y, Header.x, Header.y, Header.layer));
	return false;
}

void FCustomNavTileAssembler::ReserveMesh(const FCustomNavTileAssemblyInput& Input, FCustomNavRegionMesh& Mesh)
{
	int32 NumVertices = 0;
	int32 NumIndices = 0;
	int32 NumPolygons = 0;
	int32 NumDetailVertices = 0;
	int32 NumDetailTriangles = 0;
	for (const FCustomNavTileCandidate& Candidate : Input.Tiles)
	{
		const FCustomNavRegionMeshPtr& Source = Candidate.Output->DebugMesh;
		if (!Source.IsValid())
		{
			continue;
		}
		NumVertices += Source->PolyVertices.Num();
		NumIndices += Source->PolyIndices.Num();
		NumPolygons += Source->NumPolygons();
		NumDetailVertices += Source->DetailVertices.Num();
		NumDetailTriangles += Source->DetailTrianglePolys.Num();
	}
	Mesh.PolyVertices.Reserve(NumVertices);
	Mesh.PolyIndices.Reserve(NumIndices);
	Mesh.PolyOffsets.Reserve(NumPolygons + 1);
	Mesh.PolyOffsets.Add(0);
	Mesh.PolyAreas.Reserve(NumPolygons);
	Mesh.PolyRegions.Reserve(NumPolygons);
	Mesh.DetailVertices.Reserve(NumDetailVertices);
	Mesh.DetailTriangles.Reserve(NumDetailTriangles * IndicesPerTriangle);
	Mesh.DetailTrianglePolys.Reserve(NumDetailTriangles);
	Mesh.Tiles.Reserve(Input.Tiles.Num());
}

bool FCustomNavTileAssembler::IsCancelled(const FCustomNavCancellation* Cancellation)
{
	return Cancellation != nullptr && Cancellation->IsCancelled();
}

bool FCustomNavTileAssembler::AppendDebugMesh(
	const FCustomNavRegionMesh& Source, FCustomNavRegionMesh& Target, const FCustomNavCancellation* Cancellation)
{
	const int32 VertexBase = Target.PolyVertices.Num();
	const int32 IndexBase = Target.PolyIndices.Num();
	const int32 PolyBase = Target.NumPolygons();
	Target.PolyVertices.Append(Source.PolyVertices);
	for (const int32 Index : Source.PolyIndices)
	{
		if (IsCancelled(Cancellation))
		{
			return false;
		}
		Target.PolyIndices.Add(VertexBase + Index);
	}
	// The first offset of every tile is its 0, already present as the end of the previous tile.
	for (int32 OffsetIndex = 1; OffsetIndex < Source.PolyOffsets.Num(); ++OffsetIndex)
	{
		if (IsCancelled(Cancellation))
		{
			return false;
		}
		Target.PolyOffsets.Add(IndexBase + Source.PolyOffsets[OffsetIndex]);
	}
	Target.PolyAreas.Append(Source.PolyAreas);
	Target.PolyRegions.Append(Source.PolyRegions);
	if (Source.MeshBounds.IsValid)
	{
		Target.MeshBounds += Source.MeshBounds;
	}
	return AppendDetailMesh(Source, PolyBase, Target, Cancellation);
}

bool FCustomNavTileAssembler::AppendDetailMesh(const FCustomNavRegionMesh& Source, const int32 PolyBase,
	FCustomNavRegionMesh& Target, const FCustomNavCancellation* Cancellation)
{
	const int32 DetailVertexBase = Target.DetailVertices.Num();
	Target.DetailVertices.Append(Source.DetailVertices);
	for (const int32 Index : Source.DetailTriangles)
	{
		if (IsCancelled(Cancellation))
		{
			return false;
		}
		Target.DetailTriangles.Add(DetailVertexBase + Index);
	}
	for (const int32 PolyIndex : Source.DetailTrianglePolys)
	{
		if (IsCancelled(Cancellation))
		{
			return false;
		}
		Target.DetailTrianglePolys.Add(PolyBase + PolyIndex);
	}
	return true;
}

void FCustomNavTileAssembler::AppendTileInfo(
	const FCustomNavTileCandidate& Candidate, const FCustomNavTileGrid& Grid, FCustomNavRegionMesh& Target)
{
	const FCustomNavTileOutput& Output = *Candidate.Output;
	FCustomNavTileInfo& Info = Target.Tiles.AddDefaulted_GetRef();
	Info.Coord = Output.Coord;
	Info.CoreBounds = Grid.GetCoreBounds(Output.Coord);
	Info.SourceRevision = Output.SourceRevision;
	Info.Generation = Output.Generation;
	Info.InputRevision = Output.InputRevision;
	Info.InputContributors = Output.InputContributors;
	Info.CollectMs = Output.CollectMs;
	Info.BakeMs = Output.BakeMs;
	Info.NumInputTriangles = Output.NumInputTriangles;
	Info.NumPolygons = Output.DebugMesh.IsValid() ? Output.DebugMesh->NumPolygons() : 0;
	Info.DataSize = Output.DetourData.Num();
	Info.bRebuilt = Candidate.bIsRebuilt;
}

void FCustomNavTileAssembler::AppendTimings(const FCustomNavTileCandidate& Candidate, FCustomNavRegionMesh& Target)
{
	// Only the work done for this publication counts; reinstalled tiles were paid for by an earlier one.
	if (!Candidate.bIsRebuilt)
	{
		return;
	}
	const FCustomNavTileOutput& Output = *Candidate.Output;
	Target.StageTimingsMs.FindOrAdd(CollectStageName) += Output.CollectMs;
	if (!Output.DebugMesh.IsValid())
	{
		return;
	}
	for (const TPair<FName, double>& Stage : Output.DebugMesh->StageTimingsMs)
	{
		Target.StageTimingsMs.FindOrAdd(Stage.Key) += Stage.Value;
	}
}
