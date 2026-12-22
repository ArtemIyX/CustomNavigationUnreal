#include "Build/CustomNavigationTileGrid.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavTileDistinctCorePrecisionTest,
	"CustomNavigation.Tiles.DistinctCorePrecision", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileDistinctCorePrecisionTest::RunTest(const FString& Parameters)
{
	constexpr double LargeTranslation = 281474976710720.0;
	constexpr float DistortedCoreCellSize = 0.009765625f;
	constexpr float DistortedRasterCellSize = 0.015625f;
	constexpr float DistortedClipCellSize = 0.0078125f;
	constexpr float RepresentableCellSize = 0.0625f;
	constexpr float CoarseDistortedCoreCellSize = 64.001953125f;
	constexpr float CoarseDistortedRasterCellSize = 64.015625f;
	constexpr int32 NumAxisTiles = 2;
	constexpr int32 ClipBorderRadiusCells = 5;
	for (const float CellSize : {DistortedCoreCellSize, DistortedRasterCellSize, DistortedClipCellSize,
			 RepresentableCellSize, CoarseDistortedCoreCellSize, CoarseDistortedRasterCellSize})
	{
		FCustomNavBuildSettings Settings = FCustomNavTileTestEnv::MakeSettings(true);
		Settings.TileSizeCells = FCustomNavTileGrid::MinTileSizeCells;
		Settings.CellSize = CellSize;
		Settings.AgentRadius = CellSize == DistortedClipCellSize ? ClipBorderRadiusCells * CellSize : 0.0f;
		const double Width = static_cast<double>(CellSize) * Settings.TileSizeCells;
		const double Side = NumAxisTiles * Width;
		const FVector Size(Side, Side, FCustomNavTileTestEnv::RegionMaxZ);
		FCustomNavDiagnostics LocalDiagnostics;
		const FCustomNavTileGrid Local =
			FCustomNavTileGrid::Make(FBox(FVector::ZeroVector, Size), Settings, LocalDiagnostics);
		TestTrue(TEXT("Same grid at the origin is valid"), Local.IsValid());
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			FVector Min = FVector::ZeroVector;
			Min[Axis] = LargeTranslation;
			FCustomNavDiagnostics Diagnostics;
			const FCustomNavTileGrid Grid = FCustomNavTileGrid::Make(FBox(Min, Min + Size), Settings, Diagnostics);
			const bool bIsRepresentable = CellSize == RepresentableCellSize;
			if (Grid.IsValid() && !bIsRepresentable)
			{
				const FBox Core = Grid.GetCoreBounds(FIntPoint::ZeroValue);
				const FBox Raster = Grid.GetInputBounds(FIntPoint::ZeroValue);
				AddError(FString::Printf(TEXT("Unexpected grid: axis %d, border %d, core %.9f, raster %.9f"), Axis,
					Grid.GetBorderCells(), Core.Max[Axis] - Core.Min[Axis], Raster.Max[Axis] - Raster.Min[Axis]));
			}
			TestEqual(*FString::Printf(TEXT("Translation axis %d, cell size %.9f"), Axis, CellSize), Grid.IsValid(),
				bIsRepresentable);
			if (bIsRepresentable && Grid.IsValid())
			{
				TestEqual(TEXT("Exact seam is still addressable"), Grid.FindTileAt(Min + FVector(Width, Width, 0.0)),
					FIntPoint(1, 1));
			}
			else
			{
				TestTrue(TEXT("Imprecise grid is diagnosed"),
					Diagnostics.Contains(ECustomNavDiagnosticCode::InvalidTileGrid));
			}
		}
	}
	return true;
}

#endif
