// Created by Stalker7274

#include "Navigation/Debug/CustomNavigationDebugActor.h"
#include "Navigation/CustomNavigationTileAssembler.h"
#include "Navigation/CustomNavigationTileInfo.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Navigation/Debug/CustomNavigationDebugComponent.h"

void ACustomNavigationDebugActor::RefreshPendingTiles()
{
	const UCustomNavigationWorldSubsystem* Subsystem = BoundSubsystem.Get();
	if (!Subsystem || Subsystem->IsClosing() || RequestedKey.RegionId == NAME_None)
	{
		DebugDraw->SetPendingTiles(TArray<FIntPoint>());
		return;
	}
	DebugDraw->SetPendingTiles(Subsystem->GetRegionStatus(RequestedKey).DirtyTiles);
}

FString ACustomNavigationDebugActor::MakeTileSummary(const FCustomNavRegionMesh& Mesh)
{
	double CollectMs = 0.0;
	double BakeMs = 0.0;
	for (const FCustomNavTileInfo& Info : Mesh.Tiles)
	{
		if (!Info.bRebuilt)
		{
			continue;
		}
		CollectMs += Info.CollectMs;
		BakeMs += Info.BakeMs;
	}
	const double* AssemblyMs = Mesh.StageTimingsMs.Find(FCustomNavTileAssembler::StageName);
	const int32 NumRebuilt = Mesh.NumRebuiltTiles();
	return FString::Printf(TEXT(" | tiles %d rebuilt, %d reused; collect %.2f ms, bake %.2f ms, assembly %.2f ms"),
		NumRebuilt, Mesh.Tiles.Num() - NumRebuilt, CollectMs, BakeMs, AssemblyMs ? *AssemblyMs : 0.0);
}
