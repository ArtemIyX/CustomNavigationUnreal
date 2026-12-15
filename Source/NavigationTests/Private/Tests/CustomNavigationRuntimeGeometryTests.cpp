// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Large chunks: one that stays is still found by every tile, and one that replaces another is found at its own place
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeReplacedChunkTest, "CustomNavigation.Runtime.ReplacedChunk", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeReplacedChunkTest::RunTest(const FString& Parameters)
{
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("ReplacedChunk"));
	FBox OldBox =
		FCustomNavRuntimeTestScene::MakeObstacleBounds(FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 1)));
	FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	Region.Geometry.Add(
		FCustomNavRuntimeTestScene::MakeLargeBox(FCustomNavRuntimeTestScene::MakeRouteObstacle(Center)));
	Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeLargeBox(OldBox));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.BuildRegion(Region).IsValid())
	{
		return false;
	}
	for (const FIntPoint& Coord : {FIntPoint(0, 0), FIntPoint(1, 0), FIntPoint(0, 1)})
	{
		const FString What = FString::Printf(TEXT("Moved to %s"), *Coord.ToString());
		const FBox NewBox =
			FCustomNavRuntimeTestScene::MakeObstacleBounds(FCustomNavTileTestEnv::GetTileCenter(Center, Coord));
		// Frees the old chunk first, so the new one may get its address.
		Region.Geometry.Pop();
		Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeLargeBox(NewBox));
		FCustomNavRegionUpdateRequest Update = FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, OldBox);
		Update.DirtyBounds.Add(NewBox);
		const FCustomNavRequestHandle Handle = Env.TestAccepted(What, Env.GetRuntime().SubmitUpdate(Update));
		Env.TestBuild(What, Env.WaitForBuild(What, Handle), ECustomNavBuildStatus::Success, true);
		Env.TestMatchesFreshBuild(What, Region);
		OldBox = NewBox;
	}
	Env.TestNothingHeld(TEXT("After the last update"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeClippedUpdateTest, "CustomNavigation.Runtime.ClippedUpdate", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeClippedUpdateTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("ClippedUpdate"));
	FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, FVector::ZeroVector);
	const double HalfCellHeight = Region.Region.Settings.CellHeight / 2.0;
	Region.Region.WorldBounds.Max.Z = HalfCellHeight;

	FBox Obstacle = FCustomNavRuntimeTestScene::MakeRouteObstacle(FVector::ZeroVector);
	Obstacle.Min.Z = Region.Region.WorldBounds.Max.Z + HalfCellHeight / 2.0;
	Obstacle.Max.Z = Obstacle.Min.Z + Region.Region.Settings.CellHeight;
	const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk =
		MakeShared<FCustomNavGeometryChunk, ESPMode::ThreadSafe>();
	Chunk->Key = FCustomNavSourceKey(TEXT("ClippedObstacle"), 0);
	FCustomNavSolidVolume& Solid = Chunk->SolidVolumes.AddDefaulted_GetRef();
	Solid.MinZ = Obstacle.Min.Z;
	Solid.MaxZ = Obstacle.Max.Z;
	Solid.bSolidTop = true;
	Solid.Footprint = {FVector2D(Obstacle.Min.X, Obstacle.Min.Y), FVector2D(Obstacle.Max.X, Obstacle.Min.Y),
		FVector2D(Obstacle.Max.X, Obstacle.Max.Y), FVector2D(Obstacle.Min.X, Obstacle.Max.Y)};

	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FCustomNavRegionMeshPtr Baseline = Env.BuildRegion(Region);
	if (!Baseline.IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Region.Geometry.Add(Chunk);
	const FCustomNavRegionUpdateRequest AddSolid =
		FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, Obstacle);
	const FCustomNavRequestHandle Addition = Env.TestAccepted(TEXT("Add solid"), Runtime.SubmitUpdate(AddSolid));
	const FCustomNavBuildCompletion Added = Env.WaitForBuild(TEXT("Added solid"), Addition);
	Env.TestBuild(TEXT("Added solid"), Added, ECustomNavBuildStatus::Success, true);
	const FCustomNavRegionMeshPtr MeshWithSolid = Runtime.GetCurrentMesh(Key);
	if (!TestTrue(TEXT("The solid invalidates the region"), MeshWithSolid.IsValid() && MeshWithSolid != Baseline))
	{
		return false;
	}
	TestTrue(TEXT("The solid affects the baked floor"),
		MeshWithSolid->PolyVertices != Baseline->PolyVertices || MeshWithSolid->PolyIndices != Baseline->PolyIndices);
	Env.TestMatchesFreshBuild(TEXT("Added solid above the raster"), Region);

	Region.Geometry.Pop();
	const FCustomNavRequestHandle Removal = Env.TestAccepted(TEXT("Remove solid"),
		Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, Obstacle)));
	const FCustomNavBuildCompletion Removed = Env.WaitForBuild(TEXT("Removed solid"), Removal);
	Env.TestBuild(TEXT("Removed solid"), Removed, ECustomNavBuildStatus::Success, true);
	Env.TestMatchesFreshBuild(TEXT("Removed solid above the raster"), Region);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeFootprintTest, "CustomNavigation.Runtime.ConvexFootprints", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeFootprintTest::RunTest(const FString& Parameters)
{
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FCustomNavRegionKey Key(TEXT("ConvexFootprints"));
	const FBox Bounds = FCustomNavRuntimeTestScene::MakeRouteObstacle(FVector::ZeroVector);
	const FVector2D A(Bounds.Min.X, Bounds.Min.Y);
	const FVector2D B(Bounds.Max.X, Bounds.Min.Y);
	const FVector2D C(Bounds.Max.X, Bounds.Max.Y);
	const FVector2D D(Bounds.Min.X, Bounds.Max.Y);
	const TArray<TArray<FVector2D>> InvalidFootprints = {{A, B, (A + B) * 0.5}, {A, B, B, C, D}, {A, C, B, D}};
	TArray<TArray<FVector2D>> Footprints = InvalidFootprints;
	Footprints.Add({A, B, C, D});
	Footprints.Add({D, C, B, A});
	for (int32 Index = 0; Index < Footprints.Num(); ++Index)
	{
		FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, FVector::ZeroVector);
		const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk = MakeShared<FCustomNavGeometryChunk>();
		FCustomNavSolidVolume& Solid = Chunk->SolidVolumes.AddDefaulted_GetRef();
		Solid.MinZ = Bounds.Min.Z;
		Solid.MaxZ = Bounds.Max.Z;
		Solid.bSolidTop = true;
		Solid.Footprint = Footprints[Index];
		Region.Geometry.Add(Chunk);

		const FString What = FString::Printf(TEXT("Footprint %d"), Index);
		const FCustomNavRequestHandle Handle = Env.TestAccepted(What, Env.GetRuntime().SubmitRegion(Region));
		const FCustomNavBuildCompletion Completion = Env.WaitForBuild(What, Handle);
		const bool bIsInvalid = Index < InvalidFootprints.Num();
		Env.TestBuild(
			What, Completion, bIsInvalid ? ECustomNavBuildStatus::InvalidInput : ECustomNavBuildStatus::Success, true);
		if (bIsInvalid)
		{
			TestTrue(TEXT("Malformed solid is diagnosed"),
				Completion.Diagnostics.Contains(ECustomNavDiagnosticCode::InvalidSolidVolume));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeSolidPlanesTest, "CustomNavigation.Runtime.SolidPlaneIntersection",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeSolidPlanesTest::RunTest(const FString& Parameters)
{
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FVector Center(750000.0, -250000.0, 12000.0);
	const FBox Bounds = FCustomNavRuntimeTestScene::MakeRouteObstacle(Center);
	const double Lower = FMath::Lerp(Bounds.Min.Z, Bounds.Max.Z, 0.25);
	const double Upper = FMath::Lerp(Bounds.Min.Z, Bounds.Max.Z, 0.75);
	const FVector SlopeNormal = FVector(0.125, 0.0, 1.0).GetSafeNormal();
	const TArray<TArray<FPlane>> Cases = {{FPlane(FVector::UpVector, Lower), FPlane(FVector::DownVector, -Upper)},
		{FPlane(FVector::ForwardVector, Bounds.Min.X - 10.0)},
		{FPlane(FVector::DownVector, -Lower), FPlane(FVector(Bounds.GetCenter().X, Center.Y, Upper), SlopeNormal)}};
	const FCustomNavRegionKey Key(TEXT("SolidPlaneIntersection"));
	for (int32 Index = 0; Index < Cases.Num(); ++Index)
	{
		FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
		const TSharedRef<FCustomNavGeometryChunk, ESPMode::ThreadSafe> Chunk = MakeShared<FCustomNavGeometryChunk>();
		FCustomNavSolidVolume& Solid = Chunk->SolidVolumes.AddDefaulted_GetRef();
		Solid.MinZ = Bounds.Min.Z;
		Solid.MaxZ = Bounds.Max.Z;
		Solid.bSolidTop = true;
		Solid.Footprint = {{Bounds.Min.X, Bounds.Min.Y}, {Bounds.Max.X, Bounds.Min.Y}, {Bounds.Max.X, Bounds.Max.Y},
			{Bounds.Min.X, Bounds.Max.Y}};
		Solid.Planes = Cases[Index];
		Region.Geometry.Add(Chunk);

		const FString What = FString::Printf(TEXT("Plane set %d"), Index);
		const FCustomNavRequestHandle Handle = Env.TestAccepted(What, Env.GetRuntime().SubmitRegion(Region));
		const FCustomNavBuildCompletion Completion = Env.WaitForBuild(What, Handle);
		const bool bIsInvalid = Index != Cases.Num() - 1;
		Env.TestBuild(
			What, Completion, bIsInvalid ? ECustomNavBuildStatus::InvalidInput : ECustomNavBuildStatus::Success, true);
		TestEqual(TEXT("Only infeasible plane sets are diagnosed"),
			Completion.Diagnostics.Contains(ECustomNavDiagnosticCode::InvalidSolidVolume), bIsInvalid);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeLargeEdgeLimitTest, "CustomNavigation.Runtime.LargeEdgeLimit", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeLargeEdgeLimitTest::RunTest(const FString& Parameters)
{
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FCustomNavRegionKey Key(TEXT("LargeEdgeLimit"));
	FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, FVector::ZeroVector);
	constexpr float EdgeLimitPastIntSquare = 46341.0f;
	Region.Region.Settings.MaxEdgeLength = Region.Region.Settings.CellSize * EdgeLimitPastIntSquare;
	if (!Env.BuildRegion(Region).IsValid())
	{
		return false;
	}
	Region.Region.Settings.MaxEdgeLength = 0.0f;
	Env.TestMatchesFreshBuild(TEXT("An edge threshold larger than the tile does not tessellate it"), Region);

	Region.Region.Settings.MaxEdgeLength = TNumericLimits<float>::Max();
	if (!Env.BuildRegion(Region).IsValid())
	{
		return false;
	}
	Region.Region.Settings.MaxEdgeLength = 0.0f;
	Env.TestMatchesFreshBuild(TEXT("A threshold too large to narrow behaves like no tessellation"), Region);
	return true;
}

#endif
