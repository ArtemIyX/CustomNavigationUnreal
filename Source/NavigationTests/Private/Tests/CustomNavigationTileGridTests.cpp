// Created by Stalker7274

#include "Tests/CustomNavigationTileTestEnv.h"
#include "Tests/CustomNavigationTileBuildTimes.h"
#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Data/Struct/CustomNavigationSnapshotFrame.h"
#include "Build/CustomNavigationTileGrid.h"
#include "Misc/AutomationTest.h"
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// The grid derives core and padded input bounds for every tile and refuses regions it cannot address
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileGridBoundedOverlapTest, "CustomNavigation.Tiles.BoundedOverlap", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileGridBoundedOverlapTest::RunTest(const FString& Parameters)
{
	constexpr int32 TilesPerAxis = 16;
	constexpr int32 BucketLimit = 8;
	const FBox SmallRegion = FCustomNavTileTestEnv::MakeRegionBounds(FVector::ZeroVector);
	const double Side = TilesPerAxis * FCustomNavTileTestEnv::TileSize;
	const FBox Region(FVector(0, 0, SmallRegion.Min.Z), FVector(Side, Side, SmallRegion.Max.Z));
	FCustomNavDiagnostics Diagnostics;
	const FCustomNavTileGrid Grid =
		FCustomNavTileGrid::Make(Region, FCustomNavTileTestEnv::MakeSettings(true), Diagnostics);
	if (!TestTrue(TEXT("Maximum tile grid fits"), Grid.IsValid()))
	{
		return false;
	}
	TArray<FIntPoint> Matches;
	const FVector First = Grid.GetCoreBounds(FIntPoint::ZeroValue).GetCenter();
	const FVector Eighth = Grid.GetCoreBounds(FIntPoint(BucketLimit - 1, 0)).GetCenter();
	const FVector Ninth = Grid.GetCoreBounds(FIntPoint(BucketLimit, 0)).GetCenter();
	TestEqual(TEXT("Eight tiles fit in the buckets"),
		Grid.FindTilesWithClippedGeometry(FBox(First, Eighth), BucketLimit, Matches), BucketLimit);
	TestEqual(TEXT("Every coordinate is emitted at the limit"), Matches.Num(), BucketLimit);
	TestEqual(TEXT("Nine tiles select the wide entry"),
		Grid.FindTilesWithClippedGeometry(FBox(First, Ninth), BucketLimit, Matches), BucketLimit + 1);
	TestTrue(TEXT("Wide bounds leave no coordinates"), Matches.IsEmpty());
	const SIZE_T AllocatedBefore = Matches.GetAllocatedSize();
	TestEqual(TEXT("Full-grid bounds count every tile"),
		Grid.FindTilesWithClippedGeometry(Region, BucketLimit, Matches), FCustomNavTileGrid::MaxTiles);
	TestEqual(TEXT("Wide bounds allocate no larger buffer"), Matches.GetAllocatedSize(), AllocatedBefore);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavTileGridTest, "CustomNavigation.Tiles.Grid", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileGridTest::RunTest(const FString& Parameters)
{
	/** Small enough to keep every edit box below inside one tile's core [cm]. */
	constexpr double EditHalfSize = 50.0;
	/** Inside tile (0, 0) but within the border of tile (1, 0) [cm]. */
	constexpr double NearSeamOffset = 70.0;
	constexpr double FarAway = 10000.0;
	/** Tile size of the over-capacity cases [cells]. */
	constexpr int32 SmallTileCells = 16;
	constexpr int32 TilesPastLimit = FCustomNavTileGrid::MaxTiles + 1;
	/** 17 x 17 tiles: within the per-axis limit, over the per-region limit. */
	constexpr int32 SquareTilesPastLimit = 17;
	constexpr int64 TinyGridCells = 1000;
	constexpr double MisalignmentCm = 10.0;
	const FVector Center(1000.0, -500.0, 50.0);
	const FBox Region = FCustomNavTileTestEnv::MakeRegionBounds(Center);
	const FCustomNavBuildSettings Settings = FCustomNavTileTestEnv::MakeSettings(true);

	FCustomNavDiagnostics Diagnostics;
	const FCustomNavTileGrid Grid = FCustomNavTileGrid::Make(Region, Settings, Diagnostics);
	if (!TestTrue(FString::Printf(TEXT("Aligned 2 x 2 region accepted (%s)"), *Diagnostics.ToString()), Grid.IsValid()))
	{
		return false;
	}
	TestFalse(TEXT("No diagnostics for a valid grid"), Diagnostics.HasErrors());
	TestEqual(TEXT("Two tiles along X"), Grid.NumTilesX(), FCustomNavTileTestEnv::TilesPerAxis);
	TestEqual(TEXT("Two tiles along Y"), Grid.NumTilesY(), FCustomNavTileTestEnv::TilesPerAxis);
	TestEqual(TEXT("Tile width from cells"), Grid.GetTileWorldSize(), FCustomNavTileTestEnv::TileSize);
	TestEqual(TEXT("Border covers erosion plus padding"),
		Grid.GetBorderCells() * static_cast<double>(FCustomNavTileTestEnv::CellSize),
		FCustomNavTileTestEnv::BorderSize);
	TestTrue(TEXT("Polygon capacity per tile"), Grid.GetMaxPolysPerTile() > 0);

	const TArray<FIntPoint> AllTiles = Grid.GetAllTiles();
	TestEqual(TEXT("Every tile listed"), AllTiles.Num(), FCustomNavTileTestEnv::NumTiles);
	const FVector Border(FCustomNavTileTestEnv::BorderSize, FCustomNavTileTestEnv::BorderSize, 0.0);
	for (int32 Index = 0; Index < AllTiles.Num(); ++Index)
	{
		const FIntPoint& Coord = AllTiles[Index];
		const FString Name = Coord.ToString();
		const FBox Core = FCustomNavTileTestEnv::GetTileBounds(Center, Coord);
		TestEqual(*FString::Printf(TEXT("Tile %s in grid order"), *Name), Grid.GetTileIndex(Coord), Index);
		TestEqual(*FString::Printf(TEXT("Tile %s index round trip"), *Name), Grid.GetTileCoord(Index), Coord);
		TestEqual(*FString::Printf(TEXT("Tile %s core bounds"), *Name), Grid.GetCoreBounds(Coord), Core);
		TestEqual(
			*FString::Printf(TEXT("Tile %s input bounds"), *Name), Grid.GetInputBounds(Coord), Core.ExpandBy(Border));
		const FCustomNavSnapshotFrame Frame = Grid.MakeSnapshotFrame(Coord);
		TestEqual(*FString::Printf(TEXT("Tile %s shares the region origin"), *Name), Frame.Origin, Region.GetCenter());
		TestEqual(*FString::Printf(TEXT("Tile %s outputs its core"), *Name), Frame.WorldBounds, Core);
		TestEqual(
			*FString::Printf(TEXT("Tile %s rasterizes its input"), *Name), Frame.RasterBounds, Core.ExpandBy(Border));
	}
	TestFalse(TEXT("Coordinates outside the grid"), Grid.Contains(FIntPoint(FCustomNavTileTestEnv::TilesPerAxis, 0)));

	// The outer boundary keeps provider geometry near the region, while the raster grid stays padded.
	const FIntPoint Corner(0, 0);
	const FBox Input = Grid.GetInputBounds(Corner);
	const FBox Clip = Grid.GetClipBounds(Corner);
	TestTrue(TEXT("Outer side: geometry clipped inside the padded grid"),
		Clip.Min.X > Input.Min.X && Clip.Min.Y > Input.Min.Y);
	TestTrue(TEXT("Outer side: geometry kept up to the region edge"),
		Clip.Min.X < Region.Min.X && Clip.Min.Y < Region.Min.Y);
	TestTrue(
		TEXT("Seam side: geometry kept over the whole border"), Clip.Max.X > Input.Max.X && Clip.Max.Y > Input.Max.Y);

	// Edits map to every tile whose padded input they touch.
	const FVector Edit(EditHalfSize, EditHalfSize, EditHalfSize);
	const FVector InsideFirst = FCustomNavTileTestEnv::GetTileCenter(Center, Corner);
	const FVector NearSeam(Center.X - NearSeamOffset, InsideFirst.Y, Center.Z);
	const FVector OnSeam(Center.X, InsideFirst.Y, Center.Z);
	TestEqual(TEXT("Interior edit: one tile"), Grid.FindTilesOverlapping(FBox(InsideFirst - Edit, InsideFirst + Edit)),
		TArray<FIntPoint>{FIntPoint(0, 0)});
	TestEqual(TEXT("Edit within the neighbour's border: both tiles"),
		Grid.FindTilesOverlapping(FBox(NearSeam - Edit, NearSeam + Edit)),
		TArray<FIntPoint>{FIntPoint(0, 0), FIntPoint(1, 0)});
	TestEqual(TEXT("Edit on the X seam: both tiles"), Grid.FindTilesOverlapping(FBox(OnSeam - Edit, OnSeam + Edit)),
		TArray<FIntPoint>{FIntPoint(0, 0), FIntPoint(1, 0)});
	TestEqual(TEXT("Edit on the corner: every tile"), Grid.FindTilesOverlapping(FBox(Center - Edit, Center + Edit)),
		AllTiles);
	const FVector Outside = Center + FVector(FarAway, 0.0, 0.0);
	TestEqual(TEXT("Edit outside the region: no tile"),
		Grid.FindTilesOverlapping(FBox(Outside - Edit, Outside + Edit)).Num(), 0);

	// Refused inputs.
	FBox Misaligned = Region;
	Misaligned.Max.X += MisalignmentCm;
	FCustomNavTileTestEnv::TestGridRejected(*this, TEXT("Misaligned bounds"), Misaligned, Settings);
	FCustomNavTileTestEnv::TestGridRejected(*this, TEXT("Empty bounds"), FBox(ForceInit), Settings);
	FBox Flat = Region;
	Flat.Max.Z = Flat.Min.Z;
	FCustomNavTileTestEnv::TestGridRejected(*this, TEXT("Flat bounds"), Flat, Settings);
	FBox NonFinite = Region;
	NonFinite.Max.X = std::numeric_limits<double>::quiet_NaN();
	FCustomNavTileTestEnv::TestGridRejected(*this, TEXT("Non-finite bounds"), NonFinite, Settings);

	FCustomNavBuildSettings TooSmall = Settings;
	TooSmall.TileSizeCells = FCustomNavTileGrid::MinTileSizeCells - 1;
	FCustomNavTileTestEnv::TestGridRejected(*this, TEXT("Tile below the minimum size"), Region, TooSmall);
	FCustomNavBuildSettings TooLarge = Settings;
	TooLarge.TileSizeCells = FCustomNavTileGrid::MaxTileSizeCells + 1;
	FCustomNavTileTestEnv::TestGridRejected(*this, TEXT("Tile above the maximum size"), Region, TooLarge);
	FCustomNavBuildSettings ZeroCell = Settings;
	ZeroCell.CellSize = 0.f;
	FCustomNavTileTestEnv::TestGridRejected(*this, TEXT("Zero cell size"), Region, ZeroCell);
	FCustomNavBuildSettings NanCell = Settings;
	NanCell.CellSize = std::numeric_limits<float>::quiet_NaN();
	FCustomNavTileTestEnv::TestGridRejected(*this, TEXT("Non-finite cell size"), Region, NanCell);
	FCustomNavBuildSettings TinyGrid = Settings;
	TinyGrid.MaxGridCells = TinyGridCells;
	FCustomNavTileTestEnv::TestGridRejected(*this, TEXT("Padded tile over MaxGridCells"), Region, TinyGrid);

	FCustomNavBuildSettings SmallTiles = Settings;
	SmallTiles.TileSizeCells = SmallTileCells;
	const double SmallTile = SmallTileCells * static_cast<double>(Settings.CellSize);
	const FVector SquareSize(SquareTilesPastLimit * SmallTile, SquareTilesPastLimit * SmallTile, Region.GetSize().Z);
	FCustomNavTileTestEnv::TestGridRejected(
		*this, TEXT("More tiles than a region holds"), FBox(Region.Min, Region.Min + SquareSize), SmallTiles);
	FCustomNavBuildSettings TinyTiles = SmallTiles;
	TinyTiles.CellSize = 1.f;
	const FVector RowSize(
		TilesPastLimit * static_cast<double>(SmallTileCells), static_cast<double>(SmallTileCells), Region.GetSize().Z);
	FCustomNavTileTestEnv::TestGridRejected(
		*this, TEXT("More tiles along one axis than allowed"), FBox(Region.Min, Region.Min + RowSize), TinyTiles);
	const double TooWide = FCustomNavTileGrid::MaxRegionExtent + Settings.TileSizeCells * Settings.CellSize;
	FCustomNavTileTestEnv::TestGridRejected(*this, TEXT("Region wider than Detour's seam precision"),
		FBox(Region.Min, Region.Min + FVector(TooWide, FCustomNavTileTestEnv::TileSize, Region.GetSize().Z)), Settings);

	// The subsystem reports a refused grid through the build outcome and launches nothing.
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FCustomNavRegionKey Key(TEXT("MisalignedTiles"), TEXT("Default"));
	FCustomNavRegionRequest Request;
	Request.Key = Key;
	Request.WorldBounds = Misaligned;
	Request.Settings = Settings;
	TestTrue(TEXT("Misaligned request accepted for diagnostics"), Subsystem.RequestRegionBuild(Request) > 0);
	Env.BuildUntilIdle();
	const FCustomNavRegionStatus Status = Subsystem.GetRegionStatus(Key);
	TestEqual(TEXT("Misaligned region fails"), Status.State, ECustomNavRegionState::Failed);
	TestEqual(TEXT("Misaligned region: invalid input"), Status.LastOutcome, ECustomNavBuildStatus::InvalidInput);
	TestTrue(TEXT("Misaligned region: InvalidTileGrid diagnostic"),
		Status.LastDiagnostics.Contains(ECustomNavDiagnosticCode::InvalidTileGrid));
	TestEqual(TEXT("Misaligned region: no Recast job"), Subsystem.GetLaunchedJobCount(), 0);
	TestFalse(TEXT("Misaligned region: nothing published"), Subsystem.GetPublishedRegion(Key, true).IsValid());
	return true;
}

#endif
