// Created by Stalker7274

#include "Misc/AutomationTest.h"
#include "HAL/PlatformTime.h"
#include "Navigation/Internal/CustomNavigationRecastBuilder.h"
#include "Navigation/Internal/CustomNavigationSnapshotVolume.h"
#include "Navigation/Internal/CustomNavigationSolidTopMarker.h"
#include "Navigation/Internal/CustomNavigationVolumeMarkRange.h"
#include "Recast.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace CustomNavRecast;

namespace CustomNavigationSolidTopTests
{
constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
/** Cells of one unit from the origin, so Recast x/z coordinates are grid coordinates. */
constexpr float CellSize = 1.f;
constexpr float CellHeight = 1.f;
/** Upper bound of every field; all spans lie below it. */
constexpr float FieldTop = 64.f;
constexpr int32 WalkableHeight = 2;
constexpr int32 WalkableClimb = 1;
/** Top of the floor span in each non-empty cell, which is the y of its compact span. */
constexpr int32 FloorY = 2;
/** Marking range (Recast y) that holds the floor spans. */
constexpr float FloorMinY = 1.f;
constexpr float FloorMaxY = 3.f;
constexpr int32 FloatsPerPoint = 3;
/** Size of the fields of the geometry cases. */
constexpr int32 SmallWidth = 8;
constexpr int32 SmallHeight = 4;

/** Compact heightfield of Width x Height cells holding the given walkable spans, each (X, Z, top), one unit thick. */
bool BuildField(FAutomationTestBase& Test, const int32 Width, const int32 Height, const TArray<FIntVector>& Spans,
	rcCompactHeightfield& Out)
{
	rcContext Context(false);
	const float MinBounds[3] = {0.f, 0.f, 0.f};
	const float MaxBounds[3] = {Width * CellSize, FieldTop, Height * CellSize};
	rcHeightfield Field;
	if (!Test.TestTrue(TEXT("Heightfield created"),
			rcCreateHeightfield(&Context, Field, Width, Height, MinBounds, MaxBounds, CellSize, CellHeight)))
	{
		return false;
	}
	for (const FIntVector& Span : Spans)
	{
		const uint16 Bottom = static_cast<uint16>(Span.Z - 1);
		const uint16 Top = static_cast<uint16>(Span.Z);
		if (!rcAddSpan(&Context, Field, Span.X, Span.Y, Bottom, Top, RC_WALKABLE_AREA, WalkableClimb))
		{
			Test.AddError(FString::Printf(TEXT("Span (%d, %d, %d) not added"), Span.X, Span.Y, Span.Z));
			return false;
		}
	}
	return Test.TestTrue(TEXT("Compact heightfield built"),
		rcBuildCompactHeightfield(&Context, WalkableHeight, WalkableClimb, Field, Out));
}

/**
 * A floor span at FloorY in each cell of a Width x Height field; with EmptyPitch, every EmptyPitch-th row and column
 * stays empty.
 */
TArray<FIntVector> MakeFloor(const int32 Width, const int32 Height, const int32 EmptyPitch = 0)
{
	TArray<FIntVector> Spans;
	Spans.Reserve(Width * Height);
	for (int32 Z = 0; Z < Height; ++Z)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			const bool bIsEmpty = EmptyPitch > 0 && (X % EmptyPitch == 0 || Z % EmptyPitch == 0);
			if (!bIsEmpty)
			{
				Spans.Add(FIntVector(X, Z, FloorY));
			}
		}
	}
	return Spans;
}

TArray<FVector2D> MakeRectangle(const double MinX, const double MinZ, const double MaxX, const double MaxZ)
{
	return {FVector2D(MinX, MinZ), FVector2D(MaxX, MinZ), FVector2D(MaxX, MaxZ), FVector2D(MinX, MaxZ)};
}

/** Solid-top volume with a footprint in Recast x/z, which are also grid coordinates here. */
FCustomNavSnapshotVolume MakeVolume(const TArray<FVector2D>& Footprint)
{
	FCustomNavSnapshotVolume Volume;
	Volume.Footprint.Reserve(Footprint.Num() * FloatsPerPoint);
	for (const FVector2D& Point : Footprint)
	{
		Volume.Footprint.Add(static_cast<float>(Point.X));
		Volume.Footprint.Add(0.f);
		Volume.Footprint.Add(static_cast<float>(Point.Y));
	}
	Volume.MinY = FloorMinY;
	Volume.MaxY = FloorMaxY;
	Volume.bSolidTop = true;
	return Volume;
}

/** Area of the span at height Y in cell (X, Z), or INDEX_NONE if the cell has no such span. */
int32 FindSpanArea(const rcCompactHeightfield& Chf, const int32 X, const int32 Z, const int32 Y)
{
	const rcCompactCell& Cell = Chf.cells[X + Z * Chf.width];
	const int32 End = static_cast<int32>(Cell.index + Cell.count);
	for (int32 Index = static_cast<int32>(Cell.index); Index < End; ++Index)
	{
		if (Chf.spans[Index].y == Y)
		{
			return Chf.areas[Index];
		}
	}
	return INDEX_NONE;
}

/** Cells whose span at height Y is cleared, row by row, as "(x,z)" separated by spaces. */
FString DescribeClearedCells(const rcCompactHeightfield& Chf, const int32 Y)
{
	TArray<FString> Cells;
	for (int32 Z = 0; Z < Chf.height; ++Z)
	{
		for (int32 X = 0; X < Chf.width; ++X)
		{
			if (FindSpanArea(Chf, X, Z, Y) == RC_NULL_AREA)
			{
				Cells.Add(FString::Printf(TEXT("(%d,%d)"), X, Z));
			}
		}
	}
	return FString::Join(Cells, TEXT(" "));
}

/** Marks one footprint on a fresh small floor and lists the cleared cells. */
FString MarkSmallFloor(FAutomationTestBase& Test, const TArray<FVector2D>& Footprint)
{
	rcCompactHeightfield Chf;
	if (!BuildField(Test, SmallWidth, SmallHeight, MakeFloor(SmallWidth, SmallHeight), Chf))
	{
		return TEXT("<no field>");
	}
	FCustomNavSolidTopMarker Marker(Chf, nullptr);
	Test.TestTrue(TEXT("Marking finishes"), Marker.Mark(MakeVolume(Footprint), FloorMinY, FloorMaxY));
	return DescribeClearedCells(Chf, FloorY);
}

/** Bottom and top of the convex solids of the surface cases, around the floor spans. */
constexpr float SurfaceMinY = 0.f;
constexpr float SurfaceMaxY = 10.f;

/** Solid over the whole small floor, bounded only by its MinY / MaxY until surfaces are added. */
FCustomNavSnapshotVolume MakeSurfaceVolume()
{
	FCustomNavSnapshotVolume Volume = MakeVolume(MakeRectangle(0.0, 0.0, SmallWidth, SmallHeight));
	Volume.MinY = SurfaceMinY;
	Volume.MaxY = SurfaceMaxY;
	Volume.bSolidTop = false;
	return Volume;
}

/** Marks one solid with surfaces on a fresh small floor and lists the cleared cells. */
FString MarkSmallFloorSurfaces(
	FAutomationTestBase& Test, const FCustomNavSnapshotVolume& Volume, const FCustomNavVolumeMarkRange& Range)
{
	rcCompactHeightfield Chf;
	if (!BuildField(Test, SmallWidth, SmallHeight, MakeFloor(SmallWidth, SmallHeight), Chf))
	{
		return TEXT("<no field>");
	}
	FCustomNavSolidTopMarker Marker(Chf, nullptr);
	Test.TestTrue(TEXT("Surface marking finishes"), Marker.MarkSurfaces(Volume, Range));
	return DescribeClearedCells(Chf, FloorY);
}

/** Every cell of the small floor in columns [0, LastColumn], in the order of DescribeClearedCells. */
FString DescribeColumns(const int32 LastColumn)
{
	TArray<FString> Cells;
	for (int32 Z = 0; Z < SmallHeight; ++Z)
	{
		for (int32 X = 0; X <= LastColumn; ++X)
		{
			Cells.Add(FString::Printf(TEXT("(%d,%d)"), X, Z));
		}
	}
	return FString::Join(Cells, TEXT(" "));
}

/**
 * Reference for a diamond |x - Centre| + |z - Centre| <= Radius with integer centre and radius: a cell overlaps it
 * with positive area exactly when the L1 distance of its nearest point to the centre is below the radius.
 */
bool OverlapsDiamond(const int32 X, const int32 Z, const int32 Centre, const int32 Radius)
{
	const int32 DistanceX = FMath::Max3(0, X - Centre, Centre - (X + 1));
	const int32 DistanceZ = FMath::Max3(0, Z - Centre, Centre - (Z + 1));
	return DistanceX + DistanceZ < Radius;
}

bool OverlapsRectangle(const int32 X, const int32 Z, const FBox2D& Rectangle)
{
	return X < Rectangle.Max.X && X + 1 > Rectangle.Min.X && Z < Rectangle.Max.Y && Z + 1 > Rectangle.Min.Y;
}
}

// ---------------------------------------------------------------------------------------------------------------------
// Solid tops clear every cell their footprint overlaps with positive area, and no cell they only touch.
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavSolidTopMarkerGeometryTest, "CustomNavigation.Build.SolidTopMarker.Geometry",
	CustomNavigationSolidTopTests::Flags)

bool FCustomNavSolidTopMarkerGeometryTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationSolidTopTests;
	// Thinner than a cell and centred on the boundary between columns 4 and 5: no cell centre lies inside it.
	TestEqual(TEXT("Thin strip on a cell boundary clears both columns"),
		MarkSmallFloor(*this, MakeRectangle(4.999, 0.5, 5.001, 2.5)),
		FString(TEXT("(4,0) (5,0) (4,1) (5,1) (4,2) (5,2)")));
	TestEqual(TEXT("Footprint on cell boundaries leaves the cells beside its edges"),
		MarkSmallFloor(*this, MakeRectangle(2.0, 1.0, 3.0, 3.0)), FString(TEXT("(2,1) (2,2)")));
	// Covered cells, cells the long edge cuts, and cells it touches only at a corner: (5,1), (3,2) and (7,0).
	TestEqual(TEXT("Triangle clears the cells it overlaps and none it only touches"),
		MarkSmallFloor(*this, {FVector2D(1.0, 0.0), FVector2D(7.0, 0.0), FVector2D(1.0, 3.0)}),
		FString(TEXT("(1,0) (2,0) (3,0) (4,0) (5,0) (6,0) (1,1) (2,1) (3,1) (4,1) (1,2) (2,2)")));
	// The snapshot leaves footprints up to a few cells past the region.
	TestEqual(TEXT("Footprint past the grid edge is clamped to the grid"),
		MarkSmallFloor(*this, MakeRectangle(-3.0, -1.0, 2.5, 1.5)),
		FString(TEXT("(0,0) (1,0) (2,0) (0,1) (1,1) (2,1)")));
	TestEqual(TEXT("Footprint outside the grid clears nothing"),
		MarkSmallFloor(*this, MakeRectangle(-5.0, -5.0, -1.0, -1.0)), FString());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Only spans within the height range go, a marker serves several volumes, and a cancelled build stops the pass.
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavSolidTopMarkerSpansTest, "CustomNavigation.Build.SolidTopMarker.Spans",
	CustomNavigationSolidTopTests::Flags)

bool FCustomNavSolidTopMarkerSpansTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationSolidTopTests;
	{
		constexpr int32 BelowY = 2;
		constexpr int32 InsideY = 10;
		constexpr int32 AboveY = 20;
		constexpr int32 LowerInsideY = 9;
		constexpr int32 UpperInsideY = 11;
		constexpr float RangeMinY = 8.f;
		constexpr float RangeMaxY = 12.f;
		const TArray<FIntVector> Spans = {FIntVector(0, 0, BelowY), FIntVector(0, 0, InsideY), FIntVector(0, 0, AboveY),
			FIntVector(1, 0, LowerInsideY), FIntVector(1, 0, UpperInsideY)};
		rcCompactHeightfield Chf;
		if (BuildField(*this, 2, 1, Spans, Chf))
		{
			FCustomNavSolidTopMarker Marker(Chf, nullptr);
			TestTrue(TEXT("Marking finishes"),
				Marker.Mark(MakeVolume(MakeRectangle(0.0, 0.0, 2.0, 1.0)), RangeMinY, RangeMaxY));
			TestEqual(TEXT("Span below the range kept"), FindSpanArea(Chf, 0, 0, BelowY),
				static_cast<int32>(RC_WALKABLE_AREA));
			TestEqual(TEXT("Span within the range cleared"), FindSpanArea(Chf, 0, 0, InsideY),
				static_cast<int32>(RC_NULL_AREA));
			TestEqual(TEXT("Span above the range kept"), FindSpanArea(Chf, 0, 0, AboveY),
				static_cast<int32>(RC_WALKABLE_AREA));
			TestEqual(TEXT("Lower of two spans within the range cleared"), FindSpanArea(Chf, 1, 0, LowerInsideY),
				static_cast<int32>(RC_NULL_AREA));
			TestEqual(TEXT("Upper of two spans within the range cleared"), FindSpanArea(Chf, 1, 0, UpperInsideY),
				static_cast<int32>(RC_NULL_AREA));
		}
	}

	// The second footprint has fewer points and lies partly over cells the first one cleared.
	{
		rcCompactHeightfield Chf;
		if (BuildField(*this, SmallWidth, SmallHeight, MakeFloor(SmallWidth, SmallHeight), Chf))
		{
			FCustomNavSolidTopMarker Marker(Chf, nullptr);
			TestTrue(TEXT("First volume finishes"),
				Marker.Mark(MakeVolume(MakeRectangle(1.0, 1.0, 5.0, 3.0)), FloorMinY, FloorMaxY));
			TestTrue(TEXT("Second volume finishes"),
				Marker.Mark(
					MakeVolume({FVector2D(3.0, 0.0), FVector2D(7.0, 0.0), FVector2D(3.0, 2.0)}), FloorMinY, FloorMaxY));
			TestEqual(TEXT("Overlapping volumes clear the cells of both"), DescribeClearedCells(Chf, FloorY),
				FString(TEXT("(3,0) (4,0) (5,0) (6,0) (1,1) (2,1) (3,1) (4,1) (1,2) (2,2) (3,2) (4,2)")));
		}
	}

	{
		rcCompactHeightfield Chf;
		if (BuildField(*this, SmallWidth, SmallHeight, MakeFloor(SmallWidth, SmallHeight), Chf))
		{
			FCustomNavCancellation Cancellation;
			Cancellation.Cancel();
			FCustomNavSolidTopMarker Marker(Chf, &Cancellation);
			TestFalse(TEXT("Cancelled marking reports the cancellation"),
				Marker.Mark(MakeVolume(MakeRectangle(0.0, 0.0, SmallWidth, SmallHeight)), FloorMinY, FloorMaxY));
			TestEqual(
				TEXT("Cancelled marking stops before the first row"), DescribeClearedCells(Chf, FloorY), FString());
		}
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A broad footprint over a large grid with empty cells, then a second one over it: logs the cost of both and checks
// every cell against an exact reference.
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavSolidTopMarkerCostTest, "CustomNavigation.Build.SolidTopMarker.Cost",
	CustomNavigationSolidTopTests::Flags)

bool FCustomNavSolidTopMarkerCostTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationSolidTopTests;
	constexpr int32 GridSize = 1024;
	/** Every fourth row and column of cells is empty. */
	constexpr int32 EmptyPitch = 4;
	constexpr int32 Centre = GridSize / 2;
	constexpr int32 DiamondRadius = Centre - 2;
	constexpr double MillisecondsPerSecond = 1000.0;
	// Edges inside cells, so the cells along them are only partly covered.
	const FBox2D Rectangle(FVector2D(256.5, 100.5), FVector2D(900.25, 700.75));
	const TArray<FVector2D> Diamond = {FVector2D(Centre, Centre - DiamondRadius),
		FVector2D(Centre + DiamondRadius, Centre), FVector2D(Centre, Centre + DiamondRadius),
		FVector2D(Centre - DiamondRadius, Centre)};
	rcCompactHeightfield Chf;
	if (!BuildField(*this, GridSize, GridSize, MakeFloor(GridSize, GridSize, EmptyPitch), Chf))
	{
		return false;
	}

	FCustomNavSolidTopMarker Marker(Chf, nullptr);
	const double DiamondStart = FPlatformTime::Seconds();
	TestTrue(TEXT("Broad footprint finishes"), Marker.Mark(MakeVolume(Diamond), FloorMinY, FloorMaxY));
	const double RectangleStart = FPlatformTime::Seconds();
	TestTrue(TEXT("Overlapping footprint finishes"),
		Marker.Mark(MakeVolume(MakeRectangle(Rectangle.Min.X, Rectangle.Min.Y, Rectangle.Max.X, Rectangle.Max.Y)),
			FloorMinY, FloorMaxY));
	const double End = FPlatformTime::Seconds();
	AddInfo(FString::Printf(
		TEXT("Solid-top marking on %d x %d cells: broad footprint %.2f ms, overlapping footprint %.2f ms"), GridSize,
		GridSize, (RectangleStart - DiamondStart) * MillisecondsPerSecond,
		(End - RectangleStart) * MillisecondsPerSecond));

	int32 NumWrong = 0;
	int32 NumCleared = 0;
	for (int32 Z = 0; Z < GridSize; ++Z)
	{
		for (int32 X = 0; X < GridSize; ++X)
		{
			const int32 Area = FindSpanArea(Chf, X, Z, FloorY);
			if (Area == INDEX_NONE)
			{
				continue;
			}
			const bool bIsExpected = OverlapsDiamond(X, Z, Centre, DiamondRadius) || OverlapsRectangle(X, Z, Rectangle);
			const bool bIsCleared = Area == RC_NULL_AREA;
			NumWrong += bIsExpected != bIsCleared ? 1 : 0;
			NumCleared += bIsCleared ? 1 : 0;
		}
	}
	TestEqual(TEXT("Every overlapped floor span is cleared and every other one kept"), NumWrong, 0);
	TestTrue(TEXT("The footprints clear floor"), NumCleared > 0);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Convex solids with height surfaces: each column is cleared between the lower and upper surface there, widened by
// the range, and partly covered cells are cleared only when asked.
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavSolidTopMarkerSurfacesTest, "CustomNavigation.Build.SolidTopMarker.Surfaces",
	CustomNavigationSolidTopTests::Flags)

bool FCustomNavSolidTopMarkerSurfacesTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationSolidTopTests;
	const FCustomNavVolumeMarkRange NoWidening;
	// Sampled at cell centres: the lower surface y = x - 1.5 lies at x - 1, at or below the floor up to column 3.
	{
		FCustomNavSnapshotVolume Volume = MakeSurfaceVolume();
		Volume.LowerSurfaces.Add(FVector3f(1.f, 0.f, -1.5f));
		TestEqual(TEXT("Sloped lower surface clears the columns it passes under the floor"),
			MarkSmallFloorSurfaces(*this, Volume, NoWidening), DescribeColumns(3));
	}
	// The upper surface y = 6.5 - x lies at 6 - x, at or above the floor up to column 4.
	{
		FCustomNavSnapshotVolume Volume = MakeSurfaceVolume();
		Volume.UpperSurfaces.Add(FVector3f(-1.f, 0.f, 6.5f));
		TestEqual(TEXT("Sloped upper surface clears the columns it passes over the floor"),
			MarkSmallFloorSurfaces(*this, Volume, NoWidening), DescribeColumns(4));
	}
	{
		constexpr float FlatTopY = 2.5f;
		constexpr float KeepTopOffset = -1.f;
		FCustomNavSnapshotVolume Volume = MakeSurfaceVolume();
		Volume.UpperSurfaces.Add(FVector3f(0.f, 0.f, FlatTopY));
		TestEqual(TEXT("Flat top just above the floor clears it"), MarkSmallFloorSurfaces(*this, Volume, NoWidening),
			DescribeColumns(SmallWidth - 1));
		FCustomNavVolumeMarkRange KeepTop;
		KeepTop.TopOffset = KeepTopOffset;
		TestEqual(
			TEXT("Negative top offset keeps the floor"), MarkSmallFloorSurfaces(*this, Volume, KeepTop), FString());
	}
	{
		constexpr float RaisedBottomY = 3.2f;
		constexpr float Padding = 1.f;
		FCustomNavSnapshotVolume Volume = MakeSurfaceVolume();
		Volume.LowerSurfaces.Add(FVector3f(0.f, 0.f, RaisedBottomY));
		TestEqual(
			TEXT("Bottom above the floor keeps it"), MarkSmallFloorSurfaces(*this, Volume, NoWidening), FString());
		FCustomNavVolumeMarkRange Padded;
		Padded.BottomPadding = Padding;
		TestEqual(TEXT("Bottom padding reaches the floor"), MarkSmallFloorSurfaces(*this, Volume, Padded),
			DescribeColumns(SmallWidth - 1));
	}
	// Thinner than a cell and centred on the boundary between columns 4 and 5: no cell centre lies inside it.
	{
		FCustomNavSnapshotVolume Volume = MakeVolume(MakeRectangle(4.999, 0.5, 5.001, 2.5));
		Volume.bSolidTop = false;
		Volume.UpperSurfaces.Add(FVector3f(0.f, 0.f, FloorMaxY));
		TestEqual(TEXT("Thin strip clears nothing when sampled at cell centres"),
			MarkSmallFloorSurfaces(*this, Volume, NoWidening), FString());
		FCustomNavVolumeMarkRange Partial;
		Partial.bCoverPartialCells = true;
		TestEqual(TEXT("Thin strip clears both columns when partly covered cells count"),
			MarkSmallFloorSurfaces(*this, Volume, Partial), FString(TEXT("(4,0) (5,0) (4,1) (5,1) (4,2) (5,2)")));
	}
	return true;
}

#endif
