// Created by Stalker7274

#include "Tests/CustomNavigationSeamLinkChecker.h"
#include "Data/CustomNavigationTypes.h"
#include "Query/CustomNavigationDetourMesh.h"
#include "Misc/AutomationTest.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMesh.h"
THIRD_PARTY_INCLUDES_END

#if WITH_DEV_AUTOMATION_TESTS

using namespace CustomNavRecast;

int32 FCustomNavSeamLinkChecker::CountLinks(
	const FCustomNavRegionMesh& Mesh, const FIntPoint& FromTile, const FIntPoint& ToTile)
{
	const dtNavMesh& NavMesh = Mesh.DetourMesh->GetNavMesh();
	const dtMeshTile* const From = NavMesh.getTileAt(FromTile.X, FromTile.Y, 0);
	const dtMeshTile* const To = NavMesh.getTileAt(ToTile.X, ToTile.Y, 0);
	if (From == nullptr || To == nullptr)
	{
		return 0;
	}
	const uint32 ToIndex = NavMesh.decodePolyIdTile(NavMesh.getPolyRefBase(To));
	int32 NumLinks = 0;
	for (int32 Poly = 0; Poly < From->header->polyCount; ++Poly)
	{
		for (const FPolyRef Neighbour : FindSeamNeighbours(*From, From->polys[Poly]))
		{
			NumLinks += NavMesh.decodePolyIdTile(Neighbour) == ToIndex ? 1 : 0;
		}
	}
	return NumLinks;
}

void FCustomNavSeamLinkChecker::TestLinksBothWays(
	FAutomationTestBase& Test, const FString& What, const FCustomNavRegionMesh& Mesh)
{
	const dtNavMesh& NavMesh = Mesh.DetourMesh->GetNavMesh();
	for (int32 Index = 0; Index < NavMesh.getMaxTiles(); ++Index)
	{
		const dtMeshTile* const Tile = NavMesh.getTile(Index);
		if (Tile != nullptr && Tile->header != nullptr)
		{
			Test.TestEqual(*FString::Printf(
							   TEXT("%s: tile (%d, %d) has no one-way links"), *What, Tile->header->x, Tile->header->y),
				CountOneWayLinks(NavMesh, *Tile), 0);
		}
	}
}

TArray<FCustomNavSeamLinkChecker::FPolyRef> FCustomNavSeamLinkChecker::FindSeamNeighbours(
	const dtMeshTile& Tile, const dtPoly& Poly)
{
	TArray<FPolyRef> Neighbours;
	for (uint32 Link = Poly.firstLink; Link != DT_NULL_LINK; Link = Tile.links[Link].next)
	{
		const uint8 Edge = Tile.links[Link].edge;
		if ((Poly.neis[Edge] & DT_EXT_LINK) != 0)
		{
			Neighbours.Add(Tile.links[Link].ref);
		}
	}
	return Neighbours;
}

int32 FCustomNavSeamLinkChecker::CountOneWayLinks(const dtNavMesh& NavMesh, const dtMeshTile& Tile)
{
	const FPolyRef FirstRef = NavMesh.getPolyRefBase(&Tile);
	int32 NumOneWay = 0;
	for (int32 Poly = 0; Poly < Tile.header->polyCount; ++Poly)
	{
		for (const FPolyRef Neighbour : FindSeamNeighbours(Tile, Tile.polys[Poly]))
		{
			const dtMeshTile* OtherTile = nullptr;
			const dtPoly* OtherPoly = nullptr;
			const bool bIsValid = dtStatusSucceed(NavMesh.getTileAndPolyByRef(Neighbour, &OtherTile, &OtherPoly));
			const bool bIsLinkedBack =
				bIsValid && FindSeamNeighbours(*OtherTile, *OtherPoly).Contains(FirstRef | static_cast<FPolyRef>(Poly));
			NumOneWay += bIsLinkedBack ? 0 : 1;
		}
	}
	return NumOneWay;
}

#endif
