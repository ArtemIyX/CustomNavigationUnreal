// Created by Stalker7274

#include "Tests/CustomNavigationRaycastTestChecks.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Tests/CustomNavigationSpatialTestClient.h"
#include "Tests/CustomNavigationSpatialTestScene.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A trace crosses open seams and can start again from a polygon it reported
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRaycastOpenSeamTest, "CustomNavigation.Runtime.Raycast.OpenSeam", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRaycastOpenSeamTest::RunTest(const FString& Parameters)
{
	using FScene = FCustomNavSpatialTestScene;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("RaycastOpenSeam"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FCustomNavRegionMeshPtr Mesh = Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center));
	if (!Mesh.IsValid())
	{
		return false;
	}
	const FCustomNavSpatialTestClient Client(*this, Env.GetRuntime());
	const FCustomNavRaycastTestChecks Raycasts(*this);
	const FVector Start = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0));
	const FCustomNavRaycastRequest AcrossX =
		FScene::MakeRaycast(Key, Start, FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 0)));
	const FCustomNavRaycastResult Seam = Client.Raycast(TEXT("Across the X seam"), AcrossX);
	Raycasts.TestClear(TEXT("Across the X seam"), Seam, AcrossX, Mesh->Revision);
	TestFalse(TEXT("Across the X seam: ends in another tile"), Seam.StartPolygon == Seam.EndPolygon);
	TestEqual(TEXT("Across the X seam: on the floor"), Seam.Location.Z, Center.Z, FScene::HeightTolerance);

	const FCustomNavRaycastRequest FromPolygon = FScene::WithStartPolygon(AcrossX, Seam.StartPolygon);
	const FCustomNavRaycastResult Again = Client.Raycast(TEXT("From the start polygon"), FromPolygon);
	Raycasts.TestClear(TEXT("From the start polygon"), Again, FromPolygon, Mesh->Revision);
	TestTrue(TEXT("From the start polygon: same polygons"),
		Again.StartPolygon == Seam.StartPolygon && Again.EndPolygon == Seam.EndPolygon);

	// Off the diagonal, so the trace does not pass through the corner all four tiles share.
	constexpr double CornerMiss = 200.0;
	const FCustomNavRaycastRequest Diagonal = FScene::MakeRaycast(
		Key, Start, FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 1)) + FVector(0.0, CornerMiss, 0.0));
	Raycasts.TestClear(
		TEXT("Across both seams"), Client.Raycast(TEXT("Across both seams"), Diagonal), Diagonal, Mesh->Revision);
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// A seam to a tile that nothing connects stops the trace before it
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRaycastBlockedSeamTest, "CustomNavigation.Runtime.Raycast.BlockedSeam", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRaycastBlockedSeamTest::RunTest(const FString& Parameters)
{
	using FScene = FCustomNavSpatialTestScene;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("RaycastBlockedSeam"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FCustomNavRegionMeshPtr Mesh = Env.BuildRegion(FScene::MakeStepRegion(Key, Center));
	if (!Mesh.IsValid())
	{
		return false;
	}
	const FCustomNavSpatialTestClient Client(*this, Env.GetRuntime());
	const FCustomNavRaycastTestChecks Raycasts(*this);
	const FVector Start = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 1));
	const FCustomNavRaycastRequest Request =
		FScene::MakeRaycast(Key, Start, FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 1)));
	const FCustomNavRaycastResult Result = Client.Raycast(TEXT("Toward the raised tile"), Request);
	Raycasts.TestBlockedAtX(
		TEXT("Toward the raised tile"), Result, Request, Mesh->Revision, Center.X - FScene::EdgeTolerance);
	TestTrue(TEXT("Toward the raised tile: stops in its own tile"),
		FScene::IsOverTile(Center, FIntPoint(0, 1), Result.Location) && Result.Location.X < Center.X);
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// An excluded area beyond a seam is a boundary, and it cannot hold the start
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRaycastFilteredAreaTest, "CustomNavigation.Runtime.Raycast.FilteredArea", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRaycastFilteredAreaTest::RunTest(const FString& Parameters)
{
	using FScene = FCustomNavSpatialTestScene;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("RaycastFilteredArea"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FCustomNavRegionMeshPtr Mesh = Env.BuildRegion(FScene::MakeStripRegion(Key, Center));
	if (!Mesh.IsValid())
	{
		return false;
	}
	const FCustomNavSpatialTestClient Client(*this, Env.GetRuntime());
	const FCustomNavRaycastTestChecks Raycasts(*this);
	const FVector Start = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0));
	FCustomNavRaycastRequest Request =
		FScene::MakeRaycast(Key, Start, FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 0)));
	Raycasts.TestClear(TEXT("Every area"), Client.Raycast(TEXT("Every area"), Request), Request, Mesh->Revision);
	Request.Filter.ExcludeArea(FScene::StripArea);
	Raycasts.TestBlockedAtX(TEXT("Strip excluded"), Client.Raycast(TEXT("Strip excluded"), Request), Request,
		Mesh->Revision, Center.X + FScene::StripMinOffset);

	const double StripX = Center.X + (FScene::StripMinOffset + FScene::StripMaxOffset) / 2.0;
	const FVector StripPoint(StripX, Start.Y, Center.Z);
	FCustomNavRaycastRequest FromStrip = FScene::MakeRaycast(Key, StripPoint, Start);
	FromStrip.Filter = Request.Filter;
	Raycasts.TestFailed(TEXT("Start on the excluded strip"),
		Client.Raycast(TEXT("Start on the excluded strip"), FromStrip), ECustomNavQueryStatus::NoSurface,
		Mesh->Revision);
	const FCustomNavProjectionResult StripPolygon =
		Client.Project(TEXT("Strip polygon"), FScene::MakeProjection(Key, StripPoint));
	TestEqual(TEXT("Strip polygon: its area"), StripPolygon.Area, FScene::StripArea);
	Raycasts.TestFailed(TEXT("Excluded start polygon"),
		Client.Raycast(TEXT("Excluded start polygon"), FScene::WithStartPolygon(FromStrip, StripPolygon.Polygon)),
		ECustomNavQueryStatus::InvalidStart, Mesh->Revision);
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Start polygons of another revision or of no mesh, starts off the navmesh and too many polygons are reported
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRaycastInvalidStartTest, "CustomNavigation.Runtime.Raycast.InvalidStart", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRaycastInvalidStartTest::RunTest(const FString& Parameters)
{
	using FScene = FCustomNavSpatialTestScene;
	constexpr double FarAbove = 1000.0;
	constexpr uint64 UnknownPolygon = 0xFFFFFFFFull;
	constexpr uint64 WidePolygon = 1ull << 40;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("RaycastInvalidStart"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FCustomNavRegionMeshPtr Mesh = Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center));
	if (!Mesh.IsValid())
	{
		return false;
	}
	const FCustomNavSpatialTestClient Client(*this, Env.GetRuntime());
	const FCustomNavRaycastTestChecks Raycasts(*this);
	const FVector Start = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0));
	const FCustomNavRaycastRequest Request =
		FScene::MakeRaycast(Key, Start, FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 0)));
	const FCustomNavRaycastResult Valid = Client.Raycast(TEXT("Valid"), Request);

	FCustomNavPolygonRef Stale = Valid.StartPolygon;
	++Stale.Revision;
	Raycasts.TestFailed(TEXT("Other revision"),
		Client.Raycast(TEXT("Other revision"), FScene::WithStartPolygon(Request, Stale)),
		ECustomNavQueryStatus::InvalidStart, Mesh->Revision);
	FCustomNavPolygonRef Unknown = Valid.StartPolygon;
	Unknown.Polygon = UnknownPolygon;
	Raycasts.TestFailed(TEXT("Unknown polygon"),
		Client.Raycast(TEXT("Unknown polygon"), FScene::WithStartPolygon(Request, Unknown)),
		ECustomNavQueryStatus::InvalidStart, Mesh->Revision);
	Unknown.Polygon = WidePolygon;
	Raycasts.TestFailed(TEXT("Polygon id too wide"),
		Client.Raycast(TEXT("Polygon id too wide"), FScene::WithStartPolygon(Request, Unknown)),
		ECustomNavQueryStatus::InvalidStart, Mesh->Revision);

	FCustomNavRaycastRequest OffMesh = Request;
	OffMesh.Start.Location.Z += FarAbove;
	Raycasts.TestFailed(TEXT("Start off the navmesh"), Client.Raycast(TEXT("Start off the navmesh"), OffMesh),
		ECustomNavQueryStatus::NoSurface, Mesh->Revision);
	FCustomNavRaycastRequest Short = Request;
	Short.MaxVisitedPolygons = 1;
	Raycasts.TestFailed(TEXT("Too many polygons"), Client.Raycast(TEXT("Too many polygons"), Short),
		ECustomNavQueryStatus::QueryLimitExceeded, Mesh->Revision);
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

#endif
