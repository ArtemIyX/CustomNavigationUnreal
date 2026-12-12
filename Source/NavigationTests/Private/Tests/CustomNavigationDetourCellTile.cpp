// Created by Stalker7274

#include "Tests/CustomNavigationDetourCellTile.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourAlloc.h"
#include "Detour/DetourNavMesh.h"
#include "Detour/DetourNavMeshBuilder.h"
THIRD_PARTY_INCLUDES_END

#if WITH_DEV_AUTOMATION_TESTS

using namespace CustomNavRecast;

FCustomNavDetourCellTile::FDetourStatus FCustomNavDetourCellTile::AddTo(
	dtNavMesh& NavMesh, const FIntPoint& Coord, const int32 Layer)
{
	const uint16 Vertices[] = {0, 0, 0, 0, 0, 1, 1, 0, 1, 1, 0, 0};
	const uint16 Polygon[] = {0, 1, 2, 3, PortalMinX, Wall, PortalMaxX, Wall};
	const uint16 Flags[] = {1};
	const uint8 Areas[] = {0};
	dtNavMeshCreateParams Params{};
	Params.verts = Vertices;
	Params.vertCount = NumVertices;
	Params.polys = Polygon;
	Params.polyFlags = Flags;
	Params.polyAreas = Areas;
	Params.polyCount = 1;
	Params.nvp = NumVertices;
	Params.tileX = Coord.X;
	Params.tileY = Coord.Y;
	Params.tileLayer = Layer;
	Params.bmin[0] = Coord.X * TileSize;
	Params.bmin[2] = Coord.Y * TileSize;
	Params.bmax[0] = Params.bmin[0] + TileSize;
	Params.bmax[1] = AgentHeight;
	Params.bmax[2] = Params.bmin[2] + TileSize;
	Params.cs = TileSize;
	Params.ch = TileSize;
	Params.walkableHeight = AgentHeight;
	Params.walkableClimb = AgentMaxClimb;

	uint8* Data = nullptr;
	int32 DataSize = 0;
	if (!dtCreateNavMeshData(&Params, &Data, &DataSize))
	{
		return DT_FAILURE;
	}
	const dtStatus Status = NavMesh.addTile(Data, DataSize, DT_TILE_FREE_DATA, 0, nullptr);
	if (dtStatusFailed(Status))
	{
		dtFree(Data);
	}
	return Status;
}

#endif
