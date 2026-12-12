// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CustomNavRecast
{
class dtNavMesh;
}

/** A Detour tile made by hand: one square polygon of one cell with a portal on its minimum and maximum X edge. */
class FCustomNavDetourCellTile
{
public:
	using FDetourStatus = uint32;

	static constexpr float TileSize = 1.f;

	/** Creates the tile and installs it. Returns the status of dtNavMesh::addTile, or DT_FAILURE if there is no tile. */
	[[nodiscard]] static FDetourStatus AddTo(CustomNavRecast::dtNavMesh& NavMesh, const FIntPoint& Coord, int32 Layer);

private:
	static constexpr int32 NumVertices = 4;
	static constexpr uint16 Wall = 0xffff;
	/** Recast's portal flag with the side: 0 for minimum X, 2 for maximum X. */
	static constexpr uint16 PortalMinX = 0x8000;
	static constexpr uint16 PortalMaxX = 0x8002;
	static constexpr float AgentHeight = 2.f;
	static constexpr float AgentMaxClimb = 0.5f;
};

#endif
