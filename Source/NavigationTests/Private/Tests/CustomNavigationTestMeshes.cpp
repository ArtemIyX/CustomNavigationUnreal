// Created by Stalker7274

#include "Tests/CustomNavigationTestMeshes.h"
#include "Navigation/CustomNavigationGeometryProvider.h"
#include "Navigation/CustomNavigationStaticMeshGeometry.h"
#include "Math/RandomStream.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavStaticMeshGeometry FCustomNavTestMeshes::MakeTerrain(const int32 QuadsPerAxis, const double HalfSize)
{
	constexpr double WaveHeight = 20.0;
	constexpr double WaveLength = 300.0;
	constexpr int32 TrianglesPerQuad = 2;
	const int32 PointsPerAxis = QuadsPerAxis + 1;
	const double Step = 2.0 * HalfSize / QuadsPerAxis;
	FCustomNavStaticMeshGeometry Terrain;
	Terrain.Vertices.Reserve(PointsPerAxis * PointsPerAxis);
	for (int32 Index = 0; Index < PointsPerAxis * PointsPerAxis; ++Index)
	{
		const double X = -HalfSize + (Index % PointsPerAxis) * Step;
		const double Y = -HalfSize + (Index / PointsPerAxis) * Step;
		const double Z = WaveHeight * FMath::Sin(X / WaveLength) * FMath::Cos(Y / WaveLength);
		Terrain.Vertices.Emplace(X, Y, Z);
	}
	Terrain.Indices.Reserve(QuadsPerAxis * QuadsPerAxis * TrianglesPerQuad * TrianglePoints);
	for (int32 Quad = 0; Quad < QuadsPerAxis * QuadsPerAxis; ++Quad)
	{
		const int32 First = (Quad / QuadsPerAxis) * PointsPerAxis + Quad % QuadsPerAxis;
		const int32 Above = First + PointsPerAxis;
		Terrain.Indices.Append({First, First + 1, Above + 1, First, Above + 1, Above});
	}
	return Terrain;
}

FCustomNavStaticMeshGeometry FCustomNavTestMeshes::MakeSoup(
	FRandomStream& Random, const int32 NumTriangles, const double HalfSize, const bool bWithNonFinite)
{
	constexpr int32 WideEvery = 50;
	constexpr int32 NonFiniteEvery = 997;
	constexpr double SmallScale = 0.01;
	FCustomNavStaticMeshGeometry Soup;
	Soup.Vertices.Reserve(NumTriangles * TrianglePoints);
	Soup.Indices.Reserve(NumTriangles * TrianglePoints);
	for (int32 Triangle = 0; Triangle < NumTriangles; ++Triangle)
	{
		const FVector Center = MakeRandomPoint(Random, FVector(HalfSize));
		const double Size = Triangle % WideEvery == 0 ? HalfSize : HalfSize * SmallScale;
		for (int32 Corner = 0; Corner < TrianglePoints; ++Corner)
		{
			Soup.Indices.Add(Soup.Vertices.Add(Center + MakeRandomPoint(Random, FVector(Size))));
		}
		if (bWithNonFinite && Triangle % NonFiniteEvery == 0)
		{
			const double Value = Random.RandRange(0, 1) == 0 ? std::numeric_limits<double>::quiet_NaN()
															 : std::numeric_limits<double>::infinity();
			Soup.Vertices.Last(Random.RandRange(0, TrianglePoints - 1))[Random.RandRange(0, 2)] = Value;
		}
	}
	return Soup;
}

FBox FCustomNavTestMeshes::MakeTileBounds(const int32 Tile, const int32 TilesPerAxis, const double HalfSize)
{
	constexpr double BorderSize = 100.0;
	const double TileSize = 2.0 * HalfSize / TilesPerAxis;
	const FVector Min(
		-HalfSize + (Tile % TilesPerAxis) * TileSize, -HalfSize + (Tile / TilesPerAxis) * TileSize, -HalfSize);
	const FBox Core(Min, Min + FVector(TileSize, TileSize, 2.0 * HalfSize));
	return Core.ExpandBy(BorderSize);
}

FBox FCustomNavTestMeshes::MakeRandomBounds(FRandomStream& Random, const FBox& MeshBounds)
{
	constexpr double MaxCenter = 1.2;
	constexpr double MaxSize = 0.9;
	const FVector Center = MeshBounds.GetCenter() + MakeRandomPoint(Random, MeshBounds.GetExtent() * MaxCenter);
	return FBox::BuildAABB(Center, MakeRandomPoint(Random, MeshBounds.GetExtent() * MaxSize).GetAbs());
}

FCustomNavGeometryChunk FCustomNavTestMeshes::CropByFullScan(
	const FCustomNavGeometryChunk& Full, const FBox& KeepBounds)
{
	FCustomNavGeometryChunk Kept;
	TMap<int32, int32> VertexRemap;
	for (int32 Triangle = 0; Triangle < Full.Indices.Num() / TrianglePoints; ++Triangle)
	{
		if (!ComputeTriangleBounds(Full.Vertices, Full.Indices, Triangle).Intersect(KeepBounds))
		{
			continue;
		}
		for (int32 Corner = 0; Corner < TrianglePoints; ++Corner)
		{
			const int32 Vertex = Full.Indices[Triangle * TrianglePoints + Corner];
			const int32* const Known = VertexRemap.Find(Vertex);
			Kept.Indices.Add(Known ? *Known : VertexRemap.Add(Vertex, Kept.Vertices.Add(Full.Vertices[Vertex])));
		}
		if (!Full.TriangleAreas.IsEmpty())
		{
			Kept.TriangleAreas.Add(Full.TriangleAreas[Triangle]);
		}
	}
	return Kept;
}

FBox FCustomNavTestMeshes::ComputeTriangleBounds(
	const TConstArrayView<FVector> Vertices, const TConstArrayView<int32> Indices, const int32 Triangle)
{
	FBox Bounds(ForceInit);
	for (int32 Corner = 0; Corner < TrianglePoints; ++Corner)
	{
		Bounds += Vertices[Indices[Triangle * TrianglePoints + Corner]];
	}
	return Bounds;
}

bool FCustomNavTestMeshes::IsSamePayload(const FCustomNavGeometryChunk& A, const FCustomNavGeometryChunk& B)
{
	return A.Indices == B.Indices && A.TriangleAreas == B.TriangleAreas && A.Vertices.Num() == B.Vertices.Num()
		&& FMemory::Memcmp(A.Vertices.GetData(), B.Vertices.GetData(), A.Vertices.NumBytes()) == 0;
}

FVector FCustomNavTestMeshes::MakeRandomPoint(FRandomStream& Random, const FVector& HalfSize)
{
	const double X = Random.FRandRange(-HalfSize.X, HalfSize.X);
	const double Y = Random.FRandRange(-HalfSize.Y, HalfSize.Y);
	const double Z = Random.FRandRange(-HalfSize.Z, HalfSize.Z);
	return FVector(X, Y, Z);
}

#endif
