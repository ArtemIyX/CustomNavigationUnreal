// Created by Stalker7274

#include "Misc/AutomationTest.h"
#include "Tests/CustomNavigationDetourCellTile.h"
#include "Tests/CustomNavigationPathTestEnv.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
THIRD_PARTY_INCLUDES_END

#if WITH_DEV_AUTOMATION_TESTS

using namespace CustomNavRecast;

// ---------------------------------------------------------------------------------------------------------------------
// A tile that runs out of links says so instead of dropping the rest of them silently
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavDetourLinkPoolTest, "CustomNavigation.Workflow.Detour.LinkPool", FCustomNavPathTestEnv::Flags)

bool FCustomNavDetourLinkPoolTest::RunTest(const FString& Parameters)
{
	/** More layers than the single-cell tile can have links: four edges and the reserve for its portal. */
	constexpr int32 NumLayers = 12;
	dtNavMeshParams Params{};
	Params.tileWidth = FCustomNavDetourCellTile::TileSize;
	Params.tileHeight = FCustomNavDetourCellTile::TileSize;
	Params.maxTiles = NumLayers + 1;
	Params.maxPolys = 1;
	dtNavMesh NavMesh;
	if (!TestTrue(TEXT("Initialize navmesh"), dtStatusSucceed(NavMesh.init(&Params))))
	{
		return false;
	}
	const dtStatus FirstStatus = FCustomNavDetourCellTile::AddTo(NavMesh, FIntPoint(0, 0), 0);
	TestEqual(TEXT("First tile"), FirstStatus, DT_SUCCESS);
	const dtMeshTile* const Tile = NavMesh.getTileAt(0, 0, 0);
	if (!TestNotNull(TEXT("First tile installed"), Tile))
	{
		return false;
	}
	// Layers of one column at the same height all touch the single portal of the first tile.
	const int32 NumLinks = Tile->header->maxLinkCount;
	TestTrue(TEXT("The layers need more links than the tile has"), NumLinks < NumLayers);
	for (int32 Layer = 0; Layer < NumLayers; ++Layer)
	{
		const dtStatus Status = FCustomNavDetourCellTile::AddTo(NavMesh, FIntPoint(1, 0), Layer);
		TestTrue(*FString::Printf(TEXT("Layer %d installed"), Layer), dtStatusSucceed(Status));
		TestEqual(*FString::Printf(TEXT("Layer %d reports a missing link"), Layer),
			dtStatusDetail(Status, DT_BUFFER_TOO_SMALL), Layer >= NumLinks);
	}
	return true;
}

#endif
