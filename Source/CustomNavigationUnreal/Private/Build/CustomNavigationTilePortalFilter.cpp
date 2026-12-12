// Created by Stalker7274

#include "Build/CustomNavigationTilePortalFilter.h"

THIRD_PARTY_INCLUDES_START
#include "Recast/Recast.h"
THIRD_PARTY_INCLUDES_END

using namespace CustomNavRecast;

FCustomNavTilePortalFilter::FCustomNavTilePortalFilter(const rcCompactHeightfield& InChf, rcPolyMesh& InPolyMesh)
	: Chf(InChf)
	, PolyMesh(InPolyMesh)
{
	check(PolyMesh.borderSize > 0);
	check(PolyMesh.borderSize == Chf.borderSize);
}

void FCustomNavTilePortalFilter::CloseBlockedPortals()
{
	for (int32 PolyIndex = 0; PolyIndex < PolyMesh.npolys; ++PolyIndex)
	{
		uint16* const Neighbours = &PolyMesh.polys[(PolyIndex * 2 + 1) * PolyMesh.nvp];
		for (int32 EdgeIndex = 0; EdgeIndex < PolyMesh.nvp; ++EdgeIndex)
		{
			if (IsPortal(Neighbours[EdgeIndex]) && !IsCrossable(PolyIndex, EdgeIndex))
			{
				Neighbours[EdgeIndex] = RC_MESH_NULL_IDX;
			}
		}
	}
}

bool FCustomNavTilePortalFilter::IsPortal(const uint16 Neighbour)
{
	return Neighbour != RC_MESH_NULL_IDX && (Neighbour & PortalFlag) != 0;
}

bool FCustomNavTilePortalFilter::IsCrossable(const int32 PolyIndex, const int32 EdgeIndex) const
{
	const uint16* const Poly = &PolyMesh.polys[PolyIndex * 2 * PolyMesh.nvp];
	const bool bIsLastEdge = EdgeIndex + 1 >= PolyMesh.nvp || Poly[EdgeIndex + 1] == RC_MESH_NULL_IDX;
	FIntVector First = GetVertex(Poly[EdgeIndex]);
	FIntVector Last = GetVertex(Poly[bIsLastEdge ? 0 : EdgeIndex + 1]);
	if (First.X + First.Z > Last.X + Last.Z)
	{
		Swap(First, Last);
	}
	const int32 Length = Last.X + Last.Z - First.X - First.Z;
	const int32 Direction = Poly[PolyMesh.nvp + EdgeIndex] & DirectionMask;
	const FIntPoint Outward(rcGetDirOffsetX(Direction), rcGetDirOffsetY(Direction));
	const FIntPoint Along(FMath::Abs(Outward.Y), FMath::Abs(Outward.X));
	// A vertex lies on the minimum corner of its cell, so the tile's last cells are one before a maximum edge.
	const FIntPoint FirstCell = FIntPoint(First.X, First.Z) - Outward.ComponentMax(FIntPoint::ZeroValue);
	for (int32 Offset = 0; Offset < Length; ++Offset)
	{
		const FIntPoint Cell = FirstCell + Along * Offset;
		const float Alpha = (static_cast<float>(Offset) + CellCenter) / static_cast<float>(Length);
		const float Height = FMath::Lerp(static_cast<float>(First.Y), static_cast<float>(Last.Y), Alpha);
		if (IsConnected(Cell, FindSpan(Cell, PolyMesh.regs[PolyIndex], Height), Direction))
		{
			return true;
		}
	}
	return false;
}

bool FCustomNavTilePortalFilter::IsConnected(const FIntPoint& Cell, const int32 SpanIndex, const int32 Direction) const
{
	if (SpanIndex == INDEX_NONE)
	{
		return false;
	}
	const int32 Connection = rcGetCon(Chf.spans[SpanIndex], Direction);
	if (Connection == RC_NOT_CONNECTED)
	{
		return false;
	}
	const FIntPoint NeighbourCell = Cell + FIntPoint(rcGetDirOffsetX(Direction), rcGetDirOffsetY(Direction));
	const int32 NeighbourSpan = static_cast<int32>(Chf.cells[GetColumn(NeighbourCell)].index) + Connection;
	return Chf.areas[NeighbourSpan] != RC_NULL_AREA;
}

int32 FCustomNavTilePortalFilter::FindSpan(const FIntPoint& Cell, const FRegionId Region, const float Height) const
{
	const rcCompactCell& Column = Chf.cells[GetColumn(Cell)];
	const int32 EndSpan = static_cast<int32>(Column.index + Column.count);
	int32 NearestSpan = INDEX_NONE;
	float NearestDistance = TNumericLimits<float>::Max();
	for (int32 SpanIndex = static_cast<int32>(Column.index); SpanIndex < EndSpan; ++SpanIndex)
	{
		const float Distance = FMath::Abs(static_cast<float>(Chf.spans[SpanIndex].y) - Height);
		if (IsSpanOfRegion(SpanIndex, Region) && Distance < NearestDistance)
		{
			NearestSpan = SpanIndex;
			NearestDistance = Distance;
		}
	}
	return NearestSpan;
}

bool FCustomNavTilePortalFilter::IsSpanOfRegion(const int32 SpanIndex, const FRegionId Region) const
{
	const FRegionId SpanRegion = Chf.spans[SpanIndex].reg;
	// Recast merges polygons of several regions when it removes a vertex between them and forgets which ones.
	return Region == RC_MULTIPLE_REGS ? SpanRegion != 0 : SpanRegion == Region;
}

int32 FCustomNavTilePortalFilter::GetColumn(const FIntPoint& Cell) const
{
	const int32 Column = (Cell.Y + Chf.borderSize) * Chf.width + Cell.X + Chf.borderSize;
	checkSlow(Column >= 0 && Column < Chf.width * Chf.height);
	return Column;
}

FIntVector FCustomNavTilePortalFilter::GetVertex(const uint16 VertexIndex) const
{
	const uint16* const Vertex = &PolyMesh.verts[VertexIndex * VertexSize];
	return FIntVector(Vertex[0], Vertex[1], Vertex[2]);
}
