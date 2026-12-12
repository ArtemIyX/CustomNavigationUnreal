// Created by Stalker7274

#include "Tests/CustomNavigationTriangleBlocksChecker.h"
#include "Tests/CustomNavigationTestMeshes.h"
#include "Data/Struct/CustomNavigationStaticMeshGeometry.h"
#include "Math/RandomStream.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavTriangleBlocksChecker::FCustomNavTriangleBlocksChecker(
	FAutomationTestBase& InTest, const FString& InName, const FCustomNavStaticMeshGeometry& InGeometry)
	: Test(InTest)
	, Name(InName)
	, Geometry(InGeometry)
	, Blocks(InGeometry)
{
}

void FCustomNavTriangleBlocksChecker::TestLayout() const
{
	int32 NextTriangle = 0;
	for (int32 Block = 0; Block < Blocks.Num(); ++Block)
	{
		Test.TestEqual(FString::Printf(TEXT("%s: block %d follows the one before"), *Name, Block),
			Blocks.GetFirstTriangle(Block), NextTriangle);
		Test.TestTrue(FString::Printf(TEXT("%s: block %d is not empty"), *Name, Block),
			Blocks.GetEndTriangle(Block) > NextTriangle);
		NextTriangle = Blocks.GetEndTriangle(Block);
	}
	Test.TestEqual(FString::Printf(TEXT("%s: triangles in blocks"), *Name), NextTriangle,
		Geometry.Indices.Num() / FCustomNavTestMeshes::TrianglePoints);
}

void FCustomNavTriangleBlocksChecker::TestRandomBounds(FRandomStream& Random) const
{
	constexpr int32 NumBoxes = 50;
	const FBox MeshBounds = ComputeFiniteBounds();
	int32 NumHidden = 0;
	for (int32 Index = 0; Index < NumBoxes; ++Index)
	{
		NumHidden += CountHiddenTriangles(FCustomNavTestMeshes::MakeRandomBounds(Random, MeshBounds));
	}
	Test.TestEqual(FString::Printf(TEXT("%s: touching triangles in skipped blocks"), *Name), NumHidden, 0);
}

void FCustomNavTriangleBlocksChecker::TestNonFiniteBlocks() const
{
	constexpr double FarAway = 1.0e7;
	const FBox FarBounds(FVector(FarAway), FVector(FarAway + 1.0));
	int32 NumNonFinite = 0;
	for (int32 Block = 0; Block < Blocks.Num(); ++Block)
	{
		const bool bIsNonFinite = HasNonFiniteCorner(Block);
		NumNonFinite += bIsNonFinite ? 1 : 0;
		Test.TestEqual(FString::Printf(TEXT("%s: block %d touches a box far away"), *Name, Block),
			Blocks.MayTouch(Block, FarBounds), bIsNonFinite);
	}
	Test.TestTrue(FString::Printf(TEXT("%s: some blocks have non-finite corners"), *Name), NumNonFinite > 0);
}

double FCustomNavTriangleBlocksChecker::ComputeTouchedShare(const FBox& Bounds) const
{
	int32 NumTouched = 0;
	for (int32 Block = 0; Block < Blocks.Num(); ++Block)
	{
		NumTouched += Blocks.MayTouch(Block, Bounds) ? 1 : 0;
	}
	return static_cast<double>(NumTouched) / FMath::Max(Blocks.Num(), 1);
}

int32 FCustomNavTriangleBlocksChecker::CountHiddenTriangles(const FBox& Bounds) const
{
	int32 NumHidden = 0;
	for (int32 Triangle = 0; Triangle < Geometry.Indices.Num() / FCustomNavTestMeshes::TrianglePoints; ++Triangle)
	{
		const FBox TriangleBounds =
			FCustomNavTestMeshes::ComputeTriangleBounds(Geometry.Vertices, Geometry.Indices, Triangle);
		const int32 Block = Triangle / FCustomNavTriangleBlocks::TrianglesPerBlock;
		NumHidden += TriangleBounds.Intersect(Bounds) && !Blocks.MayTouch(Block, Bounds) ? 1 : 0;
	}
	return NumHidden;
}

bool FCustomNavTriangleBlocksChecker::HasNonFiniteCorner(const int32 Block) const
{
	const int32 EndIndex = Blocks.GetEndTriangle(Block) * FCustomNavTestMeshes::TrianglePoints;
	for (int32 Index = Blocks.GetFirstTriangle(Block) * FCustomNavTestMeshes::TrianglePoints; Index < EndIndex; ++Index)
	{
		if (Geometry.Vertices[Geometry.Indices[Index]].ContainsNaN())
		{
			return true;
		}
	}
	return false;
}

FBox FCustomNavTriangleBlocksChecker::ComputeFiniteBounds() const
{
	FBox Bounds(ForceInit);
	for (const FVector& Vertex : Geometry.Vertices)
	{
		if (!Vertex.ContainsNaN())
		{
			Bounds += Vertex;
		}
	}
	return Bounds;
}

#endif
