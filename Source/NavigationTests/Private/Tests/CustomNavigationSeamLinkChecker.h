// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

class FAutomationTestBase;
struct FCustomNavRegionMesh;

namespace CustomNavRecast
{
class dtNavMesh;
struct dtMeshTile;
struct dtPoly;
}

/** Reads the links between the Detour tiles of a published region. */
class FCustomNavSeamLinkChecker
{
public:
	/** Number of links from the polygons of one tile into the other. */
	[[nodiscard]] static int32 CountLinks(
		const FCustomNavRegionMesh& Mesh, const FIntPoint& FromTile, const FIntPoint& ToTile);
	/** Expects a link back for every link from one tile into another. */
	static void TestLinksBothWays(FAutomationTestBase& Test, const FString& What, const FCustomNavRegionMesh& Mesh);

private:
	using FPolyRef = uint32;

	/** Polygons in other tiles that the polygon is linked to. */
	[[nodiscard]] static TArray<FPolyRef> FindSeamNeighbours(
		const CustomNavRecast::dtMeshTile& Tile, const CustomNavRecast::dtPoly& Poly);
	/** Links of the tile into other tiles that have no link back. */
	[[nodiscard]] static int32 CountOneWayLinks(
		const CustomNavRecast::dtNavMesh& NavMesh, const CustomNavRecast::dtMeshTile& Tile);
};

#endif
