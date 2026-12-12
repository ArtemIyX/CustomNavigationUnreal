// Created by Stalker7274

#include "Tests/CustomNavigationTileSeamTerrain.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Geometry/CustomNavigationHardcodedProvider.h"

#if WITH_DEV_AUTOMATION_TESTS

void FCustomNavTileSeamTerrain::AddStep(
	FCustomNavHardcodedGeometryProvider& Provider, const FVector& SeamNormal, const double StepHeight)
{
	constexpr double TileSize = FCustomNavTileTestEnv::TileSize;
	const FVector Offset = SeamNormal * (0.5 * TileSize);
	const FVector2D HalfExtent(TileSize - Offset.X, TileSize - Offset.Y);
	Provider.AddPlane(-Offset, HalfExtent);
	Provider.AddPlane(Offset + FVector(0.0, 0.0, StepHeight), HalfExtent);
}

void FCustomNavTileSeamTerrain::AddFloorBesideRamp(FCustomNavHardcodedGeometryProvider& Provider, const double Rise)
{
	constexpr double TileSize = FCustomNavTileTestEnv::TileSize;
	AddSlope(Provider, FBox2D(FVector2D(-TileSize, -TileSize), FVector2D(0.0, TileSize)), 0.0, 0.0);
	AddSlope(Provider, FBox2D(FVector2D(0.0, -TileSize), FVector2D(TileSize, TileSize)), 0.0, Rise);
}

void FCustomNavTileSeamTerrain::AddHills(FCustomNavHardcodedGeometryProvider& Provider)
{
	constexpr double TileSize = FCustomNavTileTestEnv::TileSize;
	for (double MinY = -TileSize; MinY < TileSize; MinY += HillSpacing)
	{
		const double MaxY = MinY + HillSpacing;
		AddSlope(Provider, FBox2D(FVector2D(-TileSize, MinY), FVector2D(TileSize, MaxY)), GetHillHeight(MinY),
			GetHillHeight(MaxY));
	}
}

double FCustomNavTileSeamTerrain::GetHillHeight(const double Y)
{
	constexpr double Period = 2.0 * HillSpacing;
	const double Phase = FMath::Frac((Y + FCustomNavTileTestEnv::TileSize) / Period);
	return HillHeight * (1.0 - FMath::Abs(1.0 - 2.0 * Phase));
}

void FCustomNavTileSeamTerrain::AddStrips(FCustomNavHardcodedGeometryProvider& Provider, const int32 NumStrips)
{
	constexpr double TileSize = FCustomNavTileTestEnv::TileSize;
	const double HalfTile = 0.5 * TileSize;
	const double StripWidth = TileSize / NumStrips;
	for (int32 Strip = 0; Strip < NumStrips; ++Strip)
	{
		const FVector Center(-HalfTile, StripWidth * (Strip + 0.5) - TileSize, 0.0);
		Provider.AddPlane(Center, FVector2D(HalfTile, 0.5 * StripWidth), static_cast<uint8>(Strip + 1));
	}
	Provider.AddPlane(FVector(HalfTile, -HalfTile, 0.0), FVector2D(HalfTile));
	Provider.AddPlane(FVector(0.0, HalfTile, 0.0), FVector2D(TileSize, HalfTile));
}

void FCustomNavTileSeamTerrain::AddSlope(FCustomNavHardcodedGeometryProvider& Provider, const FBox2D& Footprint,
	const double MinYHeight, const double MaxYHeight)
{
	const FVector2D& Min = Footprint.Min;
	const FVector2D& Max = Footprint.Max;
	Provider.AddTriangles({FVector(Min.X, Min.Y, MinYHeight), FVector(Max.X, Min.Y, MinYHeight),
							  FVector(Max.X, Max.Y, MaxYHeight), FVector(Min.X, Max.Y, MaxYHeight)},
		{0, 1, 2, 0, 2, 3});
}

#endif
