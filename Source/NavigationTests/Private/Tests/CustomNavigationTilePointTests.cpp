// Created by Stalker7274

#include "Build/CustomNavigationTileGrid.h"
#include "Tests/CustomNavigationTilePointOffset.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Misc/AutomationTest.h"
#include <cmath>
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Tiles are half-open on both axes of a translated grid, and nothing outside the grid is clamped to it
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTilePointToTileTest, "CustomNavigation.Tiles.PointToTile", FCustomNavTileTestEnv::Flags)

bool FCustomNavTilePointToTileTest::RunTest(const FString& Parameters)
{
	constexpr double Epsilon = 0.01;
	constexpr double Width = FCustomNavTileTestEnv::TileSize;
	constexpr double OuterMax = Width * FCustomNavTileTestEnv::TilesPerAxis;
	constexpr int32 LastTile = FCustomNavTileTestEnv::TilesPerAxis - 1;
	constexpr double AboveRegion = 100000.0;
	const TArray<FCustomNavTilePointOffset> Offsets = {{-Epsilon, INDEX_NONE}, {0.0, 0}, {Epsilon, 0},
		{Width - Epsilon, 0}, {Width, 1}, {Width + Epsilon, 1}, {OuterMax - Epsilon, LastTile}, {OuterMax, INDEX_NONE}};
	const TArray<FVector> Centers = {
		FVector::ZeroVector, FVector(1000.0, -500.0, 50.0), FVector(-7654321.0, 12345678.0, -300.0)};
	const FCustomNavBuildSettings Settings = FCustomNavTileTestEnv::MakeSettings(true);
	for (const FVector& Center : Centers)
	{
		const FString Name = Center.ToString();
		const FBox Region = FCustomNavTileTestEnv::MakeRegionBounds(Center);
		FCustomNavDiagnostics Diagnostics;
		const FCustomNavTileGrid Grid = FCustomNavTileGrid::Make(Region, Settings, Diagnostics);
		if (!TestTrue(FString::Printf(TEXT("Grid at %s"), *Name), Grid.IsValid()))
		{
			return false;
		}
		for (const FCustomNavTilePointOffset& Offset : Offsets)
		{
			const FVector OnX = Region.Min + FVector(Offset.FromGridMin, Width, 0.0);
			const FVector OnY = Region.Min + FVector(0.0, Offset.FromGridMin, AboveRegion);
			TestEqual(*FString::Printf(TEXT("X offset %.2f at %s"), Offset.FromGridMin, *Name), Grid.FindTileAt(OnX),
				FIntPoint(Offset.ExpectedIndex, 1));
			TestEqual(*FString::Printf(TEXT("Y offset %.2f at %s"), Offset.FromGridMin, *Name), Grid.FindTileAt(OnY),
				FIntPoint(0, Offset.ExpectedIndex));
		}
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Points that are not finite or too far for an integer coordinate have no tile
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTilePointRefusedTest, "CustomNavigation.Tiles.PointRefused", FCustomNavTileTestEnv::Flags)

bool FCustomNavTilePointRefusedTest::RunTest(const FString& Parameters)
{
	const FIntPoint NoTile(INDEX_NONE, INDEX_NONE);
	const FVector Center(1000.0, -500.0, 50.0);
	FCustomNavDiagnostics Diagnostics;
	const FCustomNavTileGrid Grid = FCustomNavTileGrid::Make(
		FCustomNavTileTestEnv::MakeRegionBounds(Center), FCustomNavTileTestEnv::MakeSettings(true), Diagnostics);
	if (!TestTrue(TEXT("Grid"), Grid.IsValid()))
	{
		return false;
	}
	const TArray<double> NotFinite = {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(),
		-std::numeric_limits<double>::infinity()};
	for (const double Value : NotFinite)
	{
		for (int32 Axis = 0; Axis < FVector::NumComponents; ++Axis)
		{
			FVector Point = Center;
			Point[Axis] = Value;
			TestEqual(*FString::Printf(TEXT("%f on axis %d"), Value, Axis), Grid.FindTileAt(Point), NoTile);
		}
	}
	const double Largest = std::numeric_limits<double>::max();
	// 2^32 tiles past the first one, where a cast before the range check could wrap back into the grid.
	const double Wrapping = FMath::Pow(2.0, 32.0) * FCustomNavTileTestEnv::TileSize;
	for (const double Far : {Largest, -Largest, Wrapping, -Wrapping})
	{
		TestEqual(
			*FString::Printf(TEXT("Far point %g"), Far), Grid.FindTileAt(Center + FVector(Far, Far, 0.0)), NoTile);
	}
	TestEqual(TEXT("A grid that was refused has no tile"), FCustomNavTileGrid().FindTileAt(Center), NoTile);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Where tile edges are rounded, a point still belongs to the core whose bounds hold it
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTilePointRoundedEdgesTest, "CustomNavigation.Tiles.PointRoundedEdges", FCustomNavTileTestEnv::Flags)

bool FCustomNavTilePointRoundedEdgesTest::RunTest(const FString& Parameters)
{
	constexpr float InexactCellSize = 33.3f;
	constexpr int32 TilesPerAxis = 16;
	constexpr double Lowest = std::numeric_limits<double>::lowest();
	// With this tile width a plain floor is one tile too low at an edge on X, and one too high just below edges on Y.
	const FVector RegionMin(1234.567, -15000.1, -100.0);
	FCustomNavBuildSettings Settings = FCustomNavTileTestEnv::MakeSettings(true);
	Settings.CellSize = InexactCellSize;
	const double Side =
		TilesPerAxis * static_cast<double>(Settings.TileSizeCells) * static_cast<double>(InexactCellSize);
	const FBox Region(RegionMin, RegionMin + FVector(Side, Side, FCustomNavTileTestEnv::RegionMaxZ));
	FCustomNavDiagnostics Diagnostics;
	const FCustomNavTileGrid Grid = FCustomNavTileGrid::Make(Region, Settings, Diagnostics);
	if (!TestEqual(TEXT("Every tile of the inexact grid"), Grid.NumTiles(), TilesPerAxis * TilesPerAxis))
	{
		return false;
	}
	for (int32 Index = 0; Index < TilesPerAxis; ++Index)
	{
		const FIntPoint Coord(Index, Index);
		const FVector Edge = Grid.GetCoreBounds(Coord).Min;
		const FVector Below(std::nextafter(Edge.X, Lowest), std::nextafter(Edge.Y, Lowest), Edge.Z);
		TestEqual(*FString::Printf(TEXT("Minimum corner of tile %d"), Index), Grid.FindTileAt(Edge), Coord);
		// For the first tile this is INDEX_NONE, outside the grid.
		TestEqual(*FString::Printf(TEXT("Just below tile %d"), Index), Grid.FindTileAt(Below),
			FIntPoint(Index - 1, Index - 1));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTilePointCorePartitionTest, "CustomNavigation.Tiles.PointCorePartition", FCustomNavTileTestEnv::Flags)

bool FCustomNavTilePointCorePartitionTest::RunTest(const FString& Parameters)
{
	constexpr int32 LongAxisTiles = 32;
	constexpr float CellSize = 33.3f;
	constexpr double Lowest = std::numeric_limits<double>::lowest();
	constexpr double Highest = std::numeric_limits<double>::max();
	const FVector Min(1234.567, 1234.567, -100.0);
	FCustomNavBuildSettings Settings = FCustomNavTileTestEnv::MakeSettings(true);
	Settings.CellSize = CellSize;
	const double Width = static_cast<double>(CellSize) * Settings.TileSizeCells;
	for (int32 Axis = 0; Axis < 2; ++Axis)
	{
		FVector Size(Width, Width, 700.0);
		Size[Axis] = LongAxisTiles * Width;
		const FBox Region(Min, Min + Size);
		FCustomNavDiagnostics Diagnostics;
		const FCustomNavTileGrid Grid = FCustomNavTileGrid::Make(Region, Settings, Diagnostics);
		if (!TestTrue(TEXT("Translated grid is valid"), Grid.IsValid()))
		{
			return false;
		}
		for (int32 Index = 1; Index < LongAxisTiles; ++Index)
		{
			const FIntPoint Before = Axis == 0 ? FIntPoint(Index - 1, 0) : FIntPoint(0, Index - 1);
			const FIntPoint After = Axis == 0 ? FIntPoint(Index, 0) : FIntPoint(0, Index);
			const double Edge = Grid.GetCoreBounds(After).Min[Axis];
			TestTrue(TEXT("Adjacent core edges agree exactly"), Grid.GetCoreBounds(Before).Max[Axis] == Edge);
			FVector Point = Min;
			Point[Axis] = std::nextafter(Edge, Lowest);
			TestEqual(TEXT("Immediately below seam"), Grid.FindTileAt(Point), Before);
			Point[Axis] = Edge;
			TestEqual(TEXT("At seam"), Grid.FindTileAt(Point), After);
			Point[Axis] = std::nextafter(Edge, Highest);
			TestEqual(TEXT("Immediately above seam"), Grid.FindTileAt(Point), After);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavTilePointAlignedToleranceTest,
	"CustomNavigation.Tiles.PointAlignedTolerance", FCustomNavTileTestEnv::Flags)

bool FCustomNavTilePointAlignedToleranceTest::RunTest(const FString& Parameters)
{
	constexpr double ToleranceOffset = 0.01;
	constexpr double Lowest = std::numeric_limits<double>::lowest();
	constexpr double Highest = std::numeric_limits<double>::max();
	const FCustomNavBuildSettings Settings = FCustomNavTileTestEnv::MakeSettings(true);
	for (const double Offset : {-ToleranceOffset, ToleranceOffset})
	{
		FBox Region = FCustomNavTileTestEnv::MakeRegionBounds(FVector::ZeroVector);
		Region.Max.X += Offset;
		Region.Max.Y -= Offset;
		FCustomNavDiagnostics Diagnostics;
		const FCustomNavTileGrid Grid = FCustomNavTileGrid::Make(Region, Settings, Diagnostics);
		if (!TestTrue(TEXT("Grid within alignment tolerance"), Grid.IsValid()))
		{
			return false;
		}
		const FVector Inner(std::nextafter(Region.Max.X, Lowest), std::nextafter(Region.Max.Y, Lowest), 0.0);
		const FVector Outer(std::nextafter(Region.Max.X, Highest), std::nextafter(Region.Max.Y, Highest), 0.0);
		TestEqual(TEXT("Last core matches the region maximum"), Grid.GetCoreBounds(FIntPoint(1, 1)).Max, Region.Max);
		TestEqual(TEXT("Just inside the outer maximum"), Grid.FindTileAt(Inner), FIntPoint(1, 1));
		TestEqual(TEXT("On the outer maximum"), Grid.FindTileAt(Region.Max), FIntPoint(INDEX_NONE, INDEX_NONE));
		TestEqual(TEXT("Beyond the outer maximum"), Grid.FindTileAt(Outer), FIntPoint(INDEX_NONE, INDEX_NONE));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileCollapsedCoreTest, "CustomNavigation.Tiles.CollapsedCore", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileCollapsedCoreTest::RunTest(const FString& Parameters)
{
	constexpr double LargeTranslation = 9007199254740992.0;
	constexpr float TinyCellSize = 0.0078125f;
	FCustomNavBuildSettings Settings = FCustomNavTileTestEnv::MakeSettings(true);
	Settings.TileSizeCells = FCustomNavTileGrid::MinTileSizeCells;
	Settings.CellSize = TinyCellSize;
	Settings.AgentRadius = 0.0f;
	const FVector Min(LargeTranslation, 0.0, -100.0);
	const FBox Region(Min, Min + FVector(2.0, 2.0, 700.0));
	FCustomNavDiagnostics Diagnostics;
	const FCustomNavTileGrid Grid = FCustomNavTileGrid::Make(Region, Settings, Diagnostics);
	TestFalse(TEXT("Grid with collapsed world-space cores is refused"), Grid.IsValid());
	TestTrue(TEXT("Invalid grid diagnostic"), Diagnostics.Contains(ECustomNavDiagnosticCode::InvalidTileGrid));
	return true;
}

#endif
