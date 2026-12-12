// Created by Stalker7274

#include "Data/Struct/CustomNavigationRegionMesh.h"
#include "Data/Struct/CustomNavigationTileInfo.h"
#include "Debug/CustomNavigationDebugComponent.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavDebugTileBoundsTest, "CustomNavigation.Tiles.DebugOutlineBounds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCustomNavDebugTileBoundsTest::RunTest(const FString& Parameters)
{
	UCustomNavigationDebugComponent* DebugDraw = NewObject<UCustomNavigationDebugComponent>();
	const FVector Center(100.0, 200.0, 0.0);
	constexpr double SmallWidth = 8.0;
	constexpr double OldCollapseWidth = 20.0;
	constexpr double OrdinaryWidth = 1200.0;
	constexpr double Height = 100.0;
	for (const double Width : {SmallWidth, OldCollapseWidth, OrdinaryWidth})
	{
		const TSharedRef<FCustomNavRegionMesh, ESPMode::ThreadSafe> Mesh =
			MakeShared<FCustomNavRegionMesh, ESPMode::ThreadSafe>();
		FCustomNavTileInfo& Tile = Mesh->Tiles.AddDefaulted_GetRef();
		Tile.CoreBounds = FBox::BuildAABB(Center, FVector(Width / 2.0, Width / 2.0, Height / 2.0));
		DebugDraw->SetMesh(Mesh);

		// With no polygons or path, the component's bounds come solely from the tile outline.
		const FBox Outline = DebugDraw->Bounds.GetBox();
		TestTrue(TEXT("The outline has positive horizontal extents"),
			Outline.GetSize().X > 0.0 && Outline.GetSize().Y > 0.0);
		TestTrue(TEXT("The outline is inset within the tile"),
			Outline.Min.X > Tile.CoreBounds.Min.X && Outline.Max.X < Tile.CoreBounds.Max.X
				&& Outline.Min.Y > Tile.CoreBounds.Min.Y && Outline.Max.Y < Tile.CoreBounds.Max.Y);
	}
	return true;
}

#endif
