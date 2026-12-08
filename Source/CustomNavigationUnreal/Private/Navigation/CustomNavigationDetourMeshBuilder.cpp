// Created by Stalker7274

#include "Navigation/CustomNavigationDetourMeshBuilder.h"
#include "Navigation/CustomNavigationDetourMeshInput.h"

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
	const rcPolyMesh& PolyMesh = *Input.PolyMesh;
	if (PolyMesh.npolys > DT_MAX_TILE_POLYS)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::OutputTooLarge, StageName,
			FString::Printf(
				TEXT("%d polygons exceed Detour's %d-polygon tile limit; increase MaxVertsPerPoly or split the region"),
				PolyMesh.npolys, DT_MAX_TILE_POLYS));
		return nullptr;
	}
	const TArray<FPolyFlags> PolyFlags = MakePolyFlags(PolyMesh);
	dtNavMeshCreateParams Params{};
	FillCreateParams(Input, PolyFlags, Params);

	uint8* RawTileData = nullptr;
	int32 TileDataSize = 0;
	const bool bIsCreated = dtCreateNavMeshData(&Params, &RawTileData, &TileDataSize);
	FTileDataPtr TileData(RawTileData);
	if (!bIsCreated)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::DetourBuildFailed, StageName,
			FString::Printf(TEXT("dtCreateNavMeshData failed for %d vertices, %d polygons and up to %d vertices per "
								 "polygon (Detour accepts fewer than 65535 vertices and at most %d per polygon)"),
				PolyMesh.nverts, PolyMesh.npolys, PolyMesh.nvp, DT_VERTS_PER_POLYGON));
		return nullptr;
	}
	return CreateNavMesh(MoveTemp(TileData), TileDataSize, Input.Origin, Diagnostics);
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
