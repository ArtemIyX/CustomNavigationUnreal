// Created by Stalker7274

#include "Navigation/CustomNavigationDetourMeshBuilder.h"
#include "Navigation/CustomNavigationDetourMeshInput.h"
#include "Navigation/Internal/CustomNavigationSnapshotTile.h"

THIRD_PARTY_INCLUDES_START
#include "Recast/Recast.h"
#include "Detour/DetourNavMesh.h"
#include "Detour/DetourNavMeshBuilder.h"
THIRD_PARTY_INCLUDES_END

using namespace CustomNavRecast;

const FName FCustomNavDetourMeshBuilder::StageName(TEXT("DetourMesh"));

FCustomNavDetourMeshPtr FCustomNavDetourMeshBuilder::Build(
	const FCustomNavDetourMeshInput& Input, FCustomNavDiagnostics& Diagnostics)
{
	check(Input.PolyMesh != nullptr);
	check(Input.Settings != nullptr);
	if (!CheckPolyCount(*Input.PolyMesh, DT_MAX_TILE_POLYS, Diagnostics))
	{
		return nullptr;
	}
	const TArray<FPolyFlags> PolyFlags = MakePolyFlags(*Input.PolyMesh);
	dtNavMeshCreateParams Params{};
	FillCreateParams(Input, PolyFlags, Params);

	FTileDataPtr TileData;
	int32 TileDataSize = 0;
	if (!CreateTileData(Params, TileData, TileDataSize, Diagnostics))
	{
		return nullptr;
	}
	return CreateNavMesh(MoveTemp(TileData), TileDataSize, Input.Origin, Diagnostics);
}

bool FCustomNavDetourMeshBuilder::BuildTileData(
	const FCustomNavDetourMeshInput& Input, TArray<uint8>& OutData, FCustomNavDiagnostics& Diagnostics)
{
	check(Input.PolyMesh != nullptr);
	check(Input.Settings != nullptr);
	check(Input.Tile != nullptr);
	OutData.Reset();
	if (!CheckPolyCount(*Input.PolyMesh, FMath::Min(Input.Tile->MaxPolys, DT_MAX_TILE_POLYS), Diagnostics))
	{
		return false;
	}
	const TArray<FPolyFlags> PolyFlags = MakePolyFlags(*Input.PolyMesh);
	dtNavMeshCreateParams Params{};
	FillCreateParams(Input, PolyFlags, Params);
	FillTileParams(Input, Params);

	FTileDataPtr TileData;
	int32 TileDataSize = 0;
	if (!CreateTileData(Params, TileData, TileDataSize, Diagnostics))
	{
		return false;
	}
	// The game thread keeps its own copy: Detour uses installed tile data as mutable storage for links.
	OutData.SetNumUninitialized(TileDataSize);
	FMemory::Memcpy(OutData.GetData(), TileData.Get(), TileDataSize);
	return true;
}

bool FCustomNavDetourMeshBuilder::CheckPolyCount(
	const rcPolyMesh& PolyMesh, const int32 MaxPolys, FCustomNavDiagnostics& Diagnostics)
{
	if (PolyMesh.npolys <= MaxPolys)
	{
		return true;
	}
	Diagnostics.Error(ECustomNavDiagnosticCode::OutputTooLarge, StageName,
		FString::Printf(TEXT("%d polygons exceed the %d-polygon Detour tile limit; increase MaxVertsPerPoly or split "
							 "the region (tiled regions: use smaller tiles or fewer tiles)"),
			PolyMesh.npolys, MaxPolys));
	return false;
}

bool FCustomNavDetourMeshBuilder::CreateTileData(dtNavMeshCreateParams& Params, FTileDataPtr& OutTileData,
	int32& OutTileDataSize, FCustomNavDiagnostics& Diagnostics)
{
	uint8* RawTileData = nullptr;
	OutTileDataSize = 0;
	const bool bIsCreated = dtCreateNavMeshData(&Params, &RawTileData, &OutTileDataSize);
	OutTileData.Reset(RawTileData);
	if (bIsCreated)
	{
		return true;
	}
	Diagnostics.Error(ECustomNavDiagnosticCode::DetourBuildFailed, StageName,
		FString::Printf(TEXT("dtCreateNavMeshData failed for %d vertices, %d polygons and up to %d vertices per "
							 "polygon (Detour accepts fewer than 65535 vertices and at most %d per polygon)"),
			Params.vertCount, Params.polyCount, Params.nvp, DT_VERTS_PER_POLYGON));
	return false;
}

TArray<FCustomNavDetourMeshBuilder::FPolyFlags> FCustomNavDetourMeshBuilder::MakePolyFlags(const rcPolyMesh& PolyMesh)
{
	TArray<FPolyFlags> Flags;
	Flags.Reserve(PolyMesh.npolys);
	for (int32 PolyIndex = 0; PolyIndex < PolyMesh.npolys; ++PolyIndex)
	{
		const bool bIsWalkable = PolyMesh.areas[PolyIndex] != RC_NULL_AREA;
		Flags.Add(bIsWalkable ? FCustomNavDetourMesh::WalkablePolyFlag : NoPolyFlags);
	}
	return Flags;
}

void FCustomNavDetourMeshBuilder::FillCreateParams(
	const FCustomNavDetourMeshInput& Input, const TArray<FPolyFlags>& PolyFlags, dtNavMeshCreateParams& OutParams)
{
	const rcPolyMesh& PolyMesh = *Input.PolyMesh;
	const FCustomNavBuildSettings& Settings = *Input.Settings;
	OutParams.verts = PolyMesh.verts;
	OutParams.vertCount = PolyMesh.nverts;
	OutParams.polys = PolyMesh.polys;
	OutParams.polyAreas = PolyMesh.areas;
	OutParams.polyFlags = PolyFlags.GetData();
	OutParams.polyCount = PolyMesh.npolys;
	OutParams.nvp = PolyMesh.nvp;
	// Detour keeps the agent dimensions in world units, unlike the voxel counts Recast works with.
	OutParams.walkableHeight = Settings.AgentHeight;
	OutParams.walkableRadius = Settings.AgentRadius;
	OutParams.walkableClimb = Settings.AgentMaxClimb;
	rcVcopy(OutParams.bmin, PolyMesh.bmin);
	rcVcopy(OutParams.bmax, PolyMesh.bmax);
	OutParams.cs = PolyMesh.cs;
	OutParams.ch = PolyMesh.ch;
	OutParams.buildBvTree = true;
	FillDetailParams(Input, OutParams);
}

void FCustomNavDetourMeshBuilder::FillDetailParams(
	const FCustomNavDetourMeshInput& Input, dtNavMeshCreateParams& OutParams)
{
	if (Input.DetailMesh == nullptr)
	{
		return;
	}
	const rcPolyMeshDetail& DetailMesh = *Input.DetailMesh;
	OutParams.detailMeshes = DetailMesh.meshes;
	OutParams.detailVerts = DetailMesh.verts;
	OutParams.detailVertsCount = DetailMesh.nverts;
	OutParams.detailTris = DetailMesh.tris;
	OutParams.detailTriCount = DetailMesh.ntris;
}

void FCustomNavDetourMeshBuilder::FillTileParams(
	const FCustomNavDetourMeshInput& Input, dtNavMeshCreateParams& OutParams)
{
	const FCustomNavSnapshotTile& Tile = *Input.Tile;
	OutParams.tileX = Input.TileCoord.X;
	OutParams.tileY = Input.TileCoord.Y;
	OutParams.tileLayer = 0;
	// Horizontal bounds only; the vertical range stays the polygon mesh's, which every tile of the region shares.
	OutParams.bmin[0] = Tile.CoreBoundsMin.X;
	OutParams.bmin[2] = Tile.CoreBoundsMin.Z;
	OutParams.bmax[0] = Tile.CoreBoundsMax.X;
	OutParams.bmax[2] = Tile.CoreBoundsMax.Z;
}

FCustomNavDetourMeshPtr FCustomNavDetourMeshBuilder::CreateNavMesh(
	FTileDataPtr&& TileData, const int32 TileDataSize, const FVector& Origin, FCustomNavDiagnostics& Diagnostics)
{
	FCustomNavDetourMesh::FNavMeshPtr NavMesh(dtAllocNavMesh());
	if (!NavMesh.IsValid())
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::AllocationFailed, StageName, TEXT("dtAllocNavMesh failed"));
		return nullptr;
	}
	const dtStatus Status = NavMesh->init(TileData.Get(), TileDataSize, DT_TILE_FREE_DATA);
	if (dtStatusFailed(Status))
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::DetourBuildFailed, StageName,
			FString::Printf(TEXT("dtNavMesh::init failed (Detour status 0x%08x)"), static_cast<uint32>(Status)));
		return nullptr;
	}
	// The tile was added with DT_TILE_FREE_DATA: the navmesh frees the data from now on.
	static_cast<void>(TileData.Release());
	return MakeShared<FCustomNavDetourMesh, ESPMode::ThreadSafe>(MoveTemp(NavMesh), Origin, TileDataSize);
}
