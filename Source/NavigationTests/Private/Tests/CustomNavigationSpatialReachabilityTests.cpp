// Created by Stalker7274

#include "Tests/CustomNavigationReachabilityTestChecks.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationSpatialTestClient.h"
#include "Tests/CustomNavigationSpatialTestScene.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A search crosses connected seams, keeps to its budget and never reaches a tile nothing connects
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavReachabilityTilesTest, "CustomNavigation.Runtime.Reachability.Tiles", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavReachabilityTilesTest::RunTest(const FString& Parameters)
{
	using FScene = FCustomNavSpatialTestScene;
	using FChecks = FCustomNavReachabilityTestChecks;
	const FChecks Checks(*this);
	constexpr float WholeRegion = 10000.f;
	constexpr float SmallBudget = 300.f;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("ReachabilityTiles"));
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
	const double StepZ = Center.Z + FScene::StepHeight;
	const FVector Low = FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0));
	const FCustomNavReachabilityRequest Request = FScene::MakeReachability(Key, Low, WholeRegion);
	const FCustomNavReachabilityResult Floor = Client.FindReachable(TEXT("From the floor"), Request);
	Checks.TestComplete(TEXT("From the floor"), Floor, Mesh->Revision);
	Client.TestReachableOrder(TEXT("From the floor"), Floor, Mesh->Revision, Request.MaxCost);
	TestTrue(TEXT("From the floor: crosses the X seam"), FChecks::HasPolygonOver(Floor, Center, FIntPoint(1, 0)));
	TestTrue(TEXT("From the floor: crosses the Y seam"), FChecks::HasPolygonOver(Floor, Center, FIntPoint(0, 1)));
	TestEqual(
		TEXT("From the floor: nothing on the raised tile"), FChecks::CountAbove(Floor, (Center.Z + StepZ) / 2.0), 0);

	const FVector High(FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 1)).X,
		FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 1)).Y, StepZ);
	const FCustomNavReachabilityResult Raised =
		Client.FindReachable(TEXT("From the raised tile"), FScene::MakeReachability(Key, High, WholeRegion));
	Checks.TestComplete(TEXT("From the raised tile"), Raised, Mesh->Revision);
	TestEqual(TEXT("From the raised tile: only the raised tile"), FChecks::CountAbove(Raised, (Center.Z + StepZ) / 2.0),
		Raised.Polygons.Num());

	const FCustomNavReachabilityRequest Near = FScene::MakeReachability(Key, Low, SmallBudget);
	const FCustomNavReachabilityResult Budget = Client.FindReachable(TEXT("Small budget"), Near);
	Checks.TestComplete(TEXT("Small budget"), Budget, Mesh->Revision);
	Client.TestReachableOrder(TEXT("Small budget"), Budget, Mesh->Revision, Near.MaxCost);
	TestTrue(TEXT("Small budget: fewer polygons"), Budget.Polygons.Num() < Floor.Polygons.Num());
	const FCustomNavReachabilityResult Start =
		Client.FindReachable(TEXT("No budget"), FScene::MakeReachability(Key, Low, 0.f));
	Checks.TestComplete(TEXT("No budget"), Start, Mesh->Revision);
	TestEqual(TEXT("No budget: the start only"), Start.Polygons.Num(), 1);
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// An area cost makes what lies beyond the area dearer, and an excluded area cuts it off
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavReachabilityWeightedAreaTest,
	"CustomNavigation.Runtime.Reachability.WeightedArea", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavReachabilityWeightedAreaTest::RunTest(const FString& Parameters)
{
	using FScene = FCustomNavSpatialTestScene;
	using FChecks = FCustomNavReachabilityTestChecks;
	const FChecks Checks(*this);
	constexpr float Budget = 100000.f;
	constexpr float StripCost = 10.f;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("ReachabilityWeighted"));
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
	const double StripMidX = Center.X + (FScene::StripMinOffset + FScene::StripMaxOffset) / 2.0;
	FCustomNavReachabilityRequest Request =
		FScene::MakeReachability(Key, FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0)), Budget);
	const FCustomNavReachabilityResult Plain = Client.FindReachable(TEXT("Unweighted"), Request);
	Checks.TestComplete(TEXT("Unweighted"), Plain, Mesh->Revision);
	TestTrue(TEXT("Unweighted: reaches the strip"), FChecks::CountArea(Plain, FScene::StripArea) > 0);
	TestTrue(TEXT("Unweighted: reaches past the strip"), FChecks::CountBeyond(Plain, StripMidX) > 0);

	FCustomNavAreaCost StripWeight;
	StripWeight.Area = FScene::StripArea;
	StripWeight.Cost = StripCost;
	Request.AreaCosts.Add(StripWeight);
	const FCustomNavReachabilityResult Weighted = Client.FindReachable(TEXT("Weighted"), Request);
	Checks.TestComplete(TEXT("Weighted"), Weighted, Mesh->Revision);
	Client.TestReachableOrder(TEXT("Weighted"), Weighted, Mesh->Revision, Request.MaxCost);
	// Every way past the strip crosses it, which now costs StripCost times its travelled width instead of once.
	const double ShortestCrossing = FScene::StripMaxOffset - FScene::StripMinOffset - 2.0 * FScene::EdgeTolerance;
	const double MinExtraCost = (StripCost - 1.0) * ShortestCrossing / 2.0;
	Checks.TestDearerBeyond(TEXT("Weighted"), Plain, Weighted, StripMidX, MinExtraCost);

	Request.AreaCosts.Reset();
	Request.Filter.ExcludeArea(FScene::StripArea);
	const FCustomNavReachabilityResult Excluded = Client.FindReachable(TEXT("Strip excluded"), Request);
	Checks.TestComplete(TEXT("Strip excluded"), Excluded, Mesh->Revision);
	TestEqual(TEXT("Strip excluded: not entered"), FChecks::CountArea(Excluded, FScene::StripArea), 0);
	TestEqual(TEXT("Strip excluded: nothing past it"), FChecks::CountBeyond(Excluded, StripMidX), 0);
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The search and output limits each cut a search short and say so; what they return keeps its final costs
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavReachabilityTruncationTest,
	"CustomNavigation.Runtime.Reachability.Truncation", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavReachabilityTruncationTest::RunTest(const FString& Parameters)
{
	using FScene = FCustomNavSpatialTestScene;
	using FChecks = FCustomNavReachabilityTestChecks;
	const FChecks Checks(*this);
	constexpr float Budget = 100000.f;
	constexpr int32 FewPolygons = 2;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("ReachabilityTruncation"));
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
	FCustomNavReachabilityRequest Request =
		FScene::MakeReachability(Key, FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0)), Budget);
	const FCustomNavReachabilityResult Full = Client.FindReachable(TEXT("Full search"), Request);
	Checks.TestComplete(TEXT("Full search"), Full, Mesh->Revision);
	// Cutting the search halfway, not at its last polygon, tells final costs apart from costs of an unfinished search.
	const int32 HalfSearch = FMath::Max(FCustomNavReachabilityLimits::MinSearchNodes, Full.Polygons.Num() / 2);
	if (!TestTrue(TEXT("Full search: more polygons than the search limit"), HalfSearch < Full.Polygons.Num()))
	{
		return false;
	}

	Request.Limits.MaxPolygons = FewPolygons;
	const FCustomNavReachabilityResult Output = Client.FindReachable(TEXT("Output limit"), Request);
	Checks.TestTruncated(TEXT("Output limit"), Output, ECustomNavReachabilityTruncation::OutputLimit, Mesh->Revision);
	TestEqual(TEXT("Output limit: full output"), Output.Polygons.Num(), FewPolygons);
	Checks.TestPrefixOf(TEXT("Output limit"), Output, Full);

	Request.Limits = FCustomNavReachabilityLimits();
	Request.Limits.MaxSearchNodes = HalfSearch;
	const FCustomNavReachabilityResult Search = Client.FindReachable(TEXT("Search limit"), Request);
	Checks.TestTruncated(TEXT("Search limit"), Search, ECustomNavReachabilityTruncation::SearchLimit, Mesh->Revision);
	TestTrue(TEXT("Search limit: no more than the searched polygons"), Search.Polygons.Num() <= HalfSearch);
	Checks.TestPrefixOf(TEXT("Search limit"), Search, Full);
	TestFalse(TEXT("No worker used the game thread"), Env.GetGate().HasUsedGameThread());
	return true;
}

#endif
