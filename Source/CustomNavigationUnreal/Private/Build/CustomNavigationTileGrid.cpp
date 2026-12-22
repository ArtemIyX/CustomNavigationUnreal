// Created by Stalker7274

#include "Build/CustomNavigationTileGrid.h"
#include "Data/CustomNavigationTypes.h"
#include "Build/CustomNavigationSnapshotClipper.h"
#include "Build/CustomNavigationSnapshot.h"
#include "Data/Struct/CustomNavigationSnapshotFrame.h"
#include "Data/Struct/CustomNavigationSnapshotTile.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourNavMeshBuilder.h"
THIRD_PARTY_INCLUDES_END

const FName FCustomNavTileGrid::StageName(TEXT("TileGrid"));

FCustomNavTileGrid FCustomNavTileGrid::Make(
	const FBox& InRegionBounds, const FCustomNavBuildSettings& Settings, FCustomNavDiagnostics& Diagnostics)
{
	if (!ValidateTileSize(Settings, Diagnostics) || !ValidateRegion(InRegionBounds, Diagnostics))
	{
		return FCustomNavTileGrid();
	}
	FCustomNavTileGrid Grid;
	Grid.RegionBounds = InRegionBounds;
	Grid.CellSize = static_cast<double>(Settings.CellSize);
	Grid.TileWorldSize = static_cast<double>(Settings.TileSizeCells) * Grid.CellSize;
	Grid.RegionClipBounds = FCustomNavSnapshotClipper::ComputeClipBounds(InRegionBounds, Settings);
	Grid.ClipMargin = FCustomNavSnapshotClipper::GetHorizontalClipMargin(Settings);
	// Same erosion radius in cells as the Recast builder.
	Grid.BorderCells = FMath::CeilToInt(Settings.AgentRadius / Settings.CellSize) + BorderPaddingCells;

	const FVector Size = InRegionBounds.GetSize();
	const int32 CountX = Grid.CountTiles(Size.X, TEXT("X"), Diagnostics);
	const int32 CountY = Grid.CountTiles(Size.Y, TEXT("Y"), Diagnostics);
	if (CountX <= 0 || CountY <= 0)
	{
		return FCustomNavTileGrid();
	}
	Grid.TilesX = CountX;
	Grid.TilesY = CountY;
	if (!Grid.ValidateCapacity(Settings, Diagnostics) || !Grid.ValidateAxisPrecision(0, Diagnostics)
		|| !Grid.ValidateAxisPrecision(1, Diagnostics))
	{
		return FCustomNavTileGrid();
	}
	return Grid;
}

bool FCustomNavTileGrid::ValidateTileSize(const FCustomNavBuildSettings& Settings, FCustomNavDiagnostics& Diagnostics)
{
	if (!FMath::IsFinite(Settings.CellSize) || Settings.CellSize <= 0.f || !FMath::IsFinite(Settings.AgentRadius)
		|| Settings.AgentRadius < 0.f)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileGrid, StageName,
			TEXT("Tiles need a finite CellSize > 0 and AgentRadius >= 0"));
		return false;
	}
	if (Settings.TileSizeCells < MinTileSizeCells || Settings.TileSizeCells > MaxTileSizeCells)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileGrid, StageName,
			FString::Printf(TEXT("TileSizeCells must be in [%d, %d] (got %d)"), MinTileSizeCells, MaxTileSizeCells,
				Settings.TileSizeCells));
		return false;
	}
	if (FMath::CeilToDouble(Settings.AgentRadius / Settings.CellSize) > CustomNavigation::MaxErosionRadiusCells)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileGrid, StageName,
			FString::Printf(TEXT("AgentRadius / CellSize must be at most %d cells to size the tile border"),
				CustomNavigation::MaxErosionRadiusCells));
		return false;
	}
	return true;
}

bool FCustomNavTileGrid::ValidateRegion(const FBox& InRegionBounds, FCustomNavDiagnostics& Diagnostics)
{
	const bool bIsFinite = InRegionBounds.IsValid && !InRegionBounds.Min.ContainsNaN()
						&& !InRegionBounds.Max.ContainsNaN() && FMath::IsFinite(InRegionBounds.GetSize().SizeSquared());
	if (!bIsFinite || InRegionBounds.GetSize().GetMin() <= 0.0)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileGrid, StageName,
			TEXT("Tiled region bounds must be a finite box with positive size on every axis"));
		return false;
	}
	const FVector Size = InRegionBounds.GetSize();
	if (Size.X > MaxRegionExtent || Size.Y > MaxRegionExtent)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileGrid, StageName,
			FString::Printf(
				TEXT(
					"Tiled region is %.0f x %.0f cm; at most %.0f cm per horizontal axis keeps tile seams within Detour's float tolerance"),
				Size.X, Size.Y, MaxRegionExtent));
		return false;
	}
	return true;
}

int32 FCustomNavTileGrid::CountTiles(const double Size, const TCHAR* AxisName, FCustomNavDiagnostics& Diagnostics) const
{
	const double Tiles = Size / TileWorldSize;
	const double Whole = FMath::RoundToDouble(Tiles);
	const double MisalignmentCells = FMath::Abs(Size - Whole * TileWorldSize) / CellSize;
	if (Whole < 1.0 || MisalignmentCells > AlignmentToleranceCells)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileGrid, StageName,
			FString::Printf(
				TEXT(
					"Region size along %s is %.3f cm = %.4f tiles of %.3f cm; tiled regions must hold a whole number of tiles"),
				AxisName, Size, Tiles, TileWorldSize));
		return 0;
	}
	if (Whole > MaxTiles)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileGrid, StageName,
			FString::Printf(
				TEXT("Region holds %.0f tiles along %s; at most %d tiles per region"), Whole, AxisName, MaxTiles));
		return 0;
	}
	return static_cast<int32>(Whole);
}

bool FCustomNavTileGrid::ValidateCapacity(const FCustomNavBuildSettings& Settings, FCustomNavDiagnostics& Diagnostics)
{
	if (NumTiles() > MaxTiles)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileGrid, StageName,
			FString::Printf(TEXT("Region holds %d x %d = %d tiles; at most %d tiles per region"), TilesX, TilesY,
				NumTiles(), MaxTiles));
		return false;
	}
	const int64 RasterAxisCells = static_cast<int64>(Settings.TileSizeCells) + 2ll * BorderCells;
	if (RasterAxisCells * RasterAxisCells > Settings.MaxGridCells)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileGrid, StageName,
			FString::Printf(TEXT("A padded tile is %lld x %lld cells, more than MaxGridCells %lld; use smaller tiles"),
				RasterAxisCells, RasterAxisCells, Settings.MaxGridCells));
		return false;
	}
	const int32 TileBits = static_cast<int32>(FMath::CeilLogTwo(static_cast<uint32>(NumTiles())));
	MaxPolysPerTile =
		FMath::Min(static_cast<int32>(CustomNavRecast::DT_MAX_TILE_POLYS), 1 << (PolyRefIndexBits - TileBits));
	return true;
}

bool FCustomNavTileGrid::Contains(const FIntPoint& Coord) const
{
	return Coord.X >= 0 && Coord.Y >= 0 && Coord.X < TilesX && Coord.Y < TilesY;
}

int32 FCustomNavTileGrid::GetTileIndex(const FIntPoint& Coord) const
{
	check(Contains(Coord));
	return Coord.Y * TilesX + Coord.X;
}

FIntPoint FCustomNavTileGrid::GetTileCoord(const int32 Index) const
{
	check(Index >= 0 && Index < NumTiles());
	return FIntPoint(Index % TilesX, Index / TilesX);
}

FIntPoint FCustomNavTileGrid::FindTileAt(const FVector& Point) const
{
	if (!IsValid() || Point.ContainsNaN())
	{
		return FIntPoint(INDEX_NONE, INDEX_NONE);
	}
	// Same as mapping the point and the region minimum to Recast space first: both subtract the shared region centre,
	// which cancels out.
	return FIntPoint(FindAxisTile(Point.X, 0), FindAxisTile(Point.Y, 1));
}

double FCustomNavTileGrid::GetCoreEdge(const int32 Axis, const int32 Index) const
{
	const int32 Count = Axis == 0 ? TilesX : TilesY;
	return Index == Count ? RegionBounds.Max[Axis] : RegionBounds.Min[Axis] + Index * TileWorldSize;
}

bool FCustomNavTileGrid::IsAlignedDistance(const double Distance, const double Expected) const
{
	// Keep the measured distance separate from subtracting the expected one under fast floating-point optimization.
	const volatile double Measured = Distance;
	const double Error = FMath::Abs(Measured - Expected);
	return Error <= MaxWorldAlignmentError && Error / CellSize <= AlignmentToleranceCells;
}

bool FCustomNavTileGrid::ValidateAxisPrecision(const int32 Axis, FCustomNavDiagnostics& Diagnostics) const
{
	const int32 Count = Axis == 0 ? TilesX : TilesY;
	const double Min = RegionBounds.Min[Axis];
	const double Padding = BorderCells * CellSize;
	// Recast strips a fixed number of cells from the padded raster. A representable edge alone is insufficient.
	for (int32 Index = 0; Index <= Count; ++Index)
	{
		// Observe the rounded world-space values even when the compiler reassociates floating-point arithmetic.
		const volatile double RoundedEdge = GetCoreEdge(Axis, Index);
		const double Edge = RoundedEdge;
		// CountTiles already checks the outer maximum, which has no neighbouring seam.
		if (Index < Count && !IsAlignedDistance(Edge - Min, Index * TileWorldSize))
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileGrid, StageName,
				TEXT("Tile core edges cannot preserve cell alignment in world coordinates"));
			return false;
		}
		const volatile double RasterMin = Edge - Padding;
		const volatile double RasterMax = Edge + Padding;
		if ((Index < Count && !IsAlignedDistance(Edge - RasterMin, Padding))
			|| (Index > 0 && !IsAlignedDistance(RasterMax - Edge, Padding)))
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileGrid, StageName,
				TEXT("Tile raster padding cannot preserve cell alignment in world coordinates"));
			return false;
		}
	}
	if (!IsAlignedDistance(Min - RegionClipBounds.Min[Axis], ClipMargin)
		|| !IsAlignedDistance(RegionClipBounds.Max[Axis] - RegionBounds.Max[Axis], ClipMargin))
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileGrid, StageName,
			TEXT("Region clip padding cannot preserve cell alignment in world coordinates"));
		return false;
	}
	return true;
}

int32 FCustomNavTileGrid::FindAxisTile(const double Value, const int32 Axis) const
{
	if (Value < RegionBounds.Min[Axis] || Value >= RegionBounds.Max[Axis])
	{
		return INDEX_NONE;
	}
	int32 First = 0;
	int32 Last = Axis == 0 ? TilesX : TilesY;
	while (First + 1 < Last)
	{
		const int32 Middle = First + (Last - First) / 2;
		if (Value < GetCoreEdge(Axis, Middle))
		{
			Last = Middle;
		}
		else
		{
			First = Middle;
		}
	}
	return First;
}

FBox FCustomNavTileGrid::GetCoreBounds(const FIntPoint& Coord) const
{
	check(Contains(Coord));
	const FVector Min(GetCoreEdge(0, Coord.X), GetCoreEdge(1, Coord.Y), RegionBounds.Min.Z);
	const FVector Max(GetCoreEdge(0, Coord.X + 1), GetCoreEdge(1, Coord.Y + 1), RegionBounds.Max.Z);
	return FBox(Min, Max);
}

FBox FCustomNavTileGrid::GetInputBounds(const FIntPoint& Coord) const
{
	return ExpandHorizontally(GetCoreBounds(Coord), BorderCells * CellSize);
}

FBox FCustomNavTileGrid::GetClipBounds(const FIntPoint& Coord) const
{
	FBox Clip = ExpandHorizontally(GetInputBounds(Coord), ClipMargin);
	Clip.Min.Z = RegionClipBounds.Min.Z;
	Clip.Max.Z = RegionClipBounds.Max.Z;
	return Clip.Overlap(RegionClipBounds);
}

TArray<FIntPoint> FCustomNavTileGrid::FindTilesOverlapping(const FBox& Bounds) const
{
	TArray<FIntPoint> Result;
	if (!IsAffectedBy(Bounds))
	{
		return Result;
	}
	for (int32 Index = 0; Index < NumTiles(); ++Index)
	{
		const FIntPoint Coord = GetTileCoord(Index);
		if (GetInputBounds(Coord).Intersect(Bounds))
		{
			Result.Add(Coord);
		}
	}
	return Result;
}

void FCustomNavTileGrid::FindTilesWithClippedGeometry(const FBox& Bounds, TArray<FIntPoint>& OutTiles) const
{
	static_cast<void>(FindTilesWithClippedGeometry(Bounds, MaxTiles, OutTiles));
}

int32 FCustomNavTileGrid::FindTilesWithClippedGeometry(
	const FBox& Bounds, const int32 MaxToEmit, TArray<FIntPoint>& OutTiles) const
{
	OutTiles.Reset();
	if (!IsValid() || !Bounds.IsValid || !RegionClipBounds.Intersect(Bounds))
	{
		return 0;
	}

	const int32 FirstX = FindClippedAxisLimit(Bounds.Min.X, 0, false);
	const int32 FirstY = FindClippedAxisLimit(Bounds.Min.Y, 1, false);
	const int32 EndX = FindClippedAxisLimit(Bounds.Max.X, 0, true);
	const int32 EndY = FindClippedAxisLimit(Bounds.Max.Y, 1, true);
	const int32 NumMatches = FMath::Max(0, EndX - FirstX) * FMath::Max(0, EndY - FirstY);
	if (NumMatches == 0 || NumMatches > MaxToEmit)
	{
		return NumMatches;
	}

	OutTiles.Reserve(NumMatches);
	for (int32 TileY = FirstY; TileY < EndY; ++TileY)
	{
		for (int32 TileX = FirstX; TileX < EndX; ++TileX)
		{
			OutTiles.Emplace(TileX, TileY);
		}
	}
	return NumMatches;
}

int32 FCustomNavTileGrid::FindClippedAxisLimit(const double Bound, const int32 Axis, const bool bIsUpperBound) const
{
	int32 First = 0;
	int32 Last = Axis == 0 ? TilesX : TilesY;
	// Compare actual clipped edges so translated grids and inclusive seam contacts use the same bounds as baking.
	while (First < Last)
	{
		const int32 Middle = First + (Last - First) / 2;
		const FIntPoint Coord = Axis == 0 ? FIntPoint(Middle, 0) : FIntPoint(0, Middle);
		const FBox ClipBounds = GetClipBounds(Coord);
		const bool bIsBefore = bIsUpperBound ? ClipBounds.Min[Axis] <= Bound : ClipBounds.Max[Axis] < Bound;
		if (bIsBefore)
		{
			First = Middle + 1;
		}
		else
		{
			Last = Middle;
		}
	}
	return First;
}

void FCustomNavTileGrid::FindInputTiles(const FIntPoint& Coord, TArray<FIntPoint>& OutTiles) const
{
	OutTiles.Reset();
	if (!Contains(Coord))
	{
		return;
	}
	const FBox ClipBounds = GetClipBounds(Coord);
	// Keep exact boundary contacts despite rounding in the translated core and clip bounds.
	const int32 Reach = FMath::CeilToInt32((BorderCells * CellSize + ClipMargin) / TileWorldSize) + 1;
	const int32 FirstX = FMath::Max(0, Coord.X - Reach);
	const int32 FirstY = FMath::Max(0, Coord.Y - Reach);
	const int32 LastX = FMath::Min(TilesX - 1, Coord.X + Reach);
	const int32 LastY = FMath::Min(TilesY - 1, Coord.Y + Reach);
	OutTiles.Reserve((LastX - FirstX + 1) * (LastY - FirstY + 1));
	for (int32 TileY = FirstY; TileY <= LastY; ++TileY)
	{
		for (int32 TileX = FirstX; TileX <= LastX; ++TileX)
		{
			const FIntPoint Neighbour(TileX, TileY);
			if (GetCoreBounds(Neighbour).Intersect(ClipBounds))
			{
				OutTiles.Add(Neighbour);
			}
		}
	}
}

bool FCustomNavTileGrid::IsAffectedBy(const FBox& Bounds) const
{
	if (!IsValid() || !Bounds.IsValid)
	{
		return false;
	}
	const FBox AllInputs = GetInputBounds(FIntPoint::ZeroValue) + GetInputBounds(FIntPoint(TilesX - 1, TilesY - 1));
	return AllInputs.Intersect(Bounds);
}

FCustomNavSnapshotFrame FCustomNavTileGrid::MakeSnapshotFrame(const FIntPoint& Coord) const
{
	FCustomNavSnapshotFrame Frame;
	Frame.Origin = RegionBounds.GetCenter();
	Frame.WorldBounds = GetCoreBounds(Coord);
	Frame.RasterBounds = GetInputBounds(Coord);
	Frame.ClipBounds = GetClipBounds(Coord);
	return Frame;
}

FCustomNavSnapshotTile FCustomNavTileGrid::MakeSnapshotTile(const FIntPoint& Coord) const
{
	const FBox Core = GetCoreBounds(Coord);
	const FVector Origin = RegionBounds.GetCenter();
	FCustomNavSnapshotTile Tile;
	Tile.BorderCells = BorderCells;
	Tile.MaxPolys = MaxPolysPerTile;
	Tile.CoreBoundsMin = CustomNavigation::WorldToRecast(Core.Min, Origin);
	Tile.CoreBoundsMax = CustomNavigation::WorldToRecast(Core.Max, Origin);
	return Tile;
}

TArray<FIntPoint> FCustomNavTileGrid::GetAllTiles() const
{
	TArray<FIntPoint> Result;
	Result.Reserve(NumTiles());
	for (int32 Index = 0; Index < NumTiles(); ++Index)
	{
		Result.Add(GetTileCoord(Index));
	}
	return Result;
}

FBox FCustomNavTileGrid::ExpandHorizontally(const FBox& Box, const double Distance)
{
	return Box.ExpandBy(FVector(Distance, Distance, 0.0));
}
