// Created by Stalker7274

#include "Tests/CustomNavigationMeshCropTestEnv.h"
#include "Tests/CustomNavigationTestMeshes.h"
#include "Navigation/CustomNavigationGeometryProvider.h"
#include "Navigation/CustomNavigationStaticMeshGeometry.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Math/RandomStream.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Cropping sends exactly the triangles, areas and vertex order that testing every triangle of the mesh would
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavMeshCropMatchTest, "CustomNavigation.StaticMeshes.CropMatchesFullScan", FCustomNavMeshCropTestEnv::Flags)

bool FCustomNavMeshCropMatchTest::RunTest(const FString& Parameters)
{
	constexpr int32 QuadsPerAxis = 64;
	constexpr double HalfSize = 3000.0;
	constexpr int32 SoupTriangles = 3000;
	constexpr int32 FewTriangles = 20;
	FCustomNavMeshCropTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FRandomStream Random(FCustomNavMeshCropTestEnv::RandomSeed);
	FCustomNavTestMeshProvider& Provider = Env.GetProvider();
	Provider.SetGeometry(FCustomNavTestMeshes::MakeTerrain(QuadsPerAxis, HalfSize));
	Env.TestRandomCrops(TEXT("Terrain"));

	// Obstacle-only: the per-triangle areas must follow the kept triangles.
	FCustomNavStaticMeshProviderFilter Filter;
	Filter.Area = CustomNavigation::Area::Null;
	Provider.SetFilter(Filter);
	Env.TestRandomCrops(TEXT("Terrain with areas"));
	Provider.SetFilter(FCustomNavStaticMeshProviderFilter());

	// Larger and smaller meshes take turns on purpose: all crops of a provider share their scratch memory.
	Provider.SetGeometry(FCustomNavTestMeshes::MakeSoup(Random, SoupTriangles, HalfSize, false));
	Env.TestRandomCrops(TEXT("Shuffled triangles"));
	Provider.SetGeometry(FCustomNavTestMeshes::MakeSoup(Random, FewTriangles, HalfSize, false));
	Env.TestRandomCrops(TEXT("A few triangles"));
	Provider.SetGeometry(FCustomNavTestMeshes::MakeTerrain(2 * QuadsPerAxis, HalfSize));
	Env.TestRandomCrops(TEXT("Finer terrain"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Crops follow the component and its mesh; geometry that cannot be cropped is still sent, so the build can report it
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavMeshCropChangeTest, "CustomNavigation.StaticMeshes.CropFollowsChanges", FCustomNavMeshCropTestEnv::Flags)

bool FCustomNavMeshCropChangeTest::RunTest(const FString& Parameters)
{
	constexpr int32 QuadsPerAxis = 64;
	constexpr double HalfSize = 3000.0;
	constexpr double SmallerHalfSize = 1000.0;
	/** Keeps a part of the mesh at each place it is moved to. */
	const FVector FarLocation(20000.0, -15000.0, 700.0);
	const FRotator Tilt(20.0, 35.0, -10.0);
	const FVector MirroredScale(-1.5, 0.5, 2.0);
	FCustomNavMeshCropTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavTestMeshProvider& Provider = Env.GetProvider();
	Provider.SetGeometry(FCustomNavTestMeshes::MakeTerrain(QuadsPerAxis, HalfSize));
	Env.TestRandomCrops(TEXT("At the origin"));
	Env.GetComponent().SetWorldLocation(FarLocation);
	Env.TestRandomCrops(TEXT("Moved"));
	Env.GetComponent().SetWorldTransform(FTransform(Tilt, FarLocation, MirroredScale));
	Env.TestRandomCrops(TEXT("Rotated, mirrored and scaled"));
	Provider.SetGeometry(FCustomNavTestMeshes::MakeTerrain(QuadsPerAxis, SmallerHalfSize));
	Env.TestRandomCrops(TEXT("Another mesh"));

	FCustomNavStaticMeshGeometry Malformed = FCustomNavTestMeshes::MakeTerrain(QuadsPerAxis, HalfSize);
	Malformed.Indices.Last() = Malformed.Vertices.Num();
	const int32 NumIndices = Malformed.Indices.Num();
	Provider.SetGeometry(MoveTemp(Malformed));
	const FBox CornerBounds = FBox::BuildAABB(FarLocation, FVector(SmallerHalfSize));
	TestEqual(TEXT("Malformed mesh is sent whole"), Env.Collect(CornerBounds).Indices.Num(), NumIndices);
	Provider.SetGeometry(FCustomNavTestMeshes::MakeTerrain(QuadsPerAxis, HalfSize));
	Env.TestRandomCrops(TEXT("Repaired mesh"));
	return true;
}

#endif
