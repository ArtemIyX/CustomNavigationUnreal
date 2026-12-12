// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

namespace CustomNavRecast
{
struct rcCompactHeightfield;
struct rcPolyMesh;
}

/**
 * Closes the portals of a tile that the agent cannot cross. Recast marks every polygon edge on the tile border as a
 * portal, and Detour links the portals of two tiles by height alone, up to twice the agent's climb apart. The compact
 * heightfield also holds the neighbour's cells next to the border, so it knows which spans connect across the seam by
 * the same rules as inside the tile. Both tiles see the same geometry there and close the same crossings.
 */
class FCustomNavTilePortalFilter
{
public:
	/** Chf is the padded heightfield that PolyMesh was built from. */
	FCustomNavTilePortalFilter(
		const CustomNavRecast::rcCompactHeightfield& InChf, CustomNavRecast::rcPolyMesh& InPolyMesh);

	/** Turns every portal edge without a single connected cell into a wall. */
	void CloseBlockedPortals();

private:
	using FRegionId = uint16;

	/** Recast marks a portal edge with this flag and the direction it faces; a wall has every bit set. */
	static constexpr uint16 PortalFlag = 0x8000;
	static constexpr uint16 DirectionMask = 0xf;
	static constexpr int32 VertexSize = 3;
	static constexpr float CellCenter = 0.5f;

	[[nodiscard]] static bool IsPortal(uint16 Neighbour);
	[[nodiscard]] bool IsCrossable(int32 PolyIndex, int32 EdgeIndex) const;
	/** True if the span of the polygon in this cell connects to a walkable span in Direction. */
	[[nodiscard]] bool IsConnected(const FIntPoint& Cell, int32 SpanIndex, int32 Direction) const;
	/** Span of the region in this cell that is nearest to Height, or INDEX_NONE. */
	[[nodiscard]] int32 FindSpan(const FIntPoint& Cell, FRegionId Region, float Height) const;
	[[nodiscard]] bool IsSpanOfRegion(int32 SpanIndex, FRegionId Region) const;
	[[nodiscard]] int32 GetColumn(const FIntPoint& Cell) const;
	/** Cell coordinates in X and Z and the height in Y, relative to the tile's core. */
	[[nodiscard]] FIntVector GetVertex(uint16 VertexIndex) const;

	const CustomNavRecast::rcCompactHeightfield& Chf;
	CustomNavRecast::rcPolyMesh& PolyMesh;
};
