// Created by Stalker7274

#include "Build/CustomNavigationTileGrid.h"
#include "Query/CustomNavigationDetourMesh.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavTileDataBudgetTest, "CustomNavigation.Tiles.AssemblyDataBudget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCustomNavTileDataBudgetTest::RunTest(const FString& Parameters)
{
	constexpr int32 MaxBytes = FCustomNavDetourMesh::MaxTileDataBytes;
	constexpr int32 MaxTiles = FCustomNavTileGrid::MaxTiles;
	constexpr int32 BytesPerTile = MaxBytes / MaxTiles + 1;
	const int32 AtLimit[] = {MaxBytes - 1, 0, 1};
	int32 TotalBytes = 0;
	TestTrue(
		TEXT("A total at the limit is accepted"), FCustomNavDetourMesh::TryCalculateTileDataBytes(AtLimit, TotalBytes));
	TestEqual(TEXT("The total at the limit stays representable"), TotalBytes, MaxBytes);

	TArray<int32> Oversized;
	Oversized.Init(BytesPerTile, MaxTiles);
	constexpr int32 PreviousTotal = 42;
	TotalBytes = PreviousTotal;
	TestFalse(TEXT("Individually valid tile sizes can exceed the aggregate budget"),
		FCustomNavDetourMesh::TryCalculateTileDataBytes(Oversized, TotalBytes));
	TestEqual(TEXT("Rejected sizes preserve the caller's total"), TotalBytes, PreviousTotal);
	return true;
}

#endif
