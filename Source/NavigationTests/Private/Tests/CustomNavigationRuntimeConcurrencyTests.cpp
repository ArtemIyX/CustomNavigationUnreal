// Created by Stalker7274

#include "Tests/CustomNavigationRuntimePathClient.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Several threads ask for routes while one region is rebuilt over and over and the other one stays as it is
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeConcurrencyTest, "CustomNavigation.Runtime.Concurrency", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeConcurrencyTest::RunTest(const FString& Parameters)
{
	constexpr int32 NumUpdates = 100;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey ChangingKey(TEXT("Changing"));
	const FCustomNavRegionKey StableKey(TEXT("Stable"));
	const FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(ChangingKey, Center);
	const FCustomNavPathSubmission ChangingPath = FCustomNavRuntimeTestScene::MakeCrossTilePath(ChangingKey, Center);
	const FCustomNavPathSubmission StablePath = FCustomNavRuntimeTestScene::MakeCrossTilePath(StableKey, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	FCustomNavRuntimeConfig Config;
	Config.NumQueryWorkers = 2;
	if (!Env.Init(Config) || !Env.BuildRegion(Region).IsValid()
		|| !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(StableKey, Center)).IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FBox Obstacle = FCustomNavRuntimeTestScene::MakeRouteObstacle(Center);
	FCustomNavRuntimeTestScene::FGeometry BlockedGeometry = Region.Geometry;
	BlockedGeometry.Add(FCustomNavRuntimeTestScene::MakeBox(Obstacle));
	const FCustomNavRegionUpdateRequest Block =
		FCustomNavRuntimeTestScene::MakeUpdate(ChangingKey, BlockedGeometry, Obstacle);
	const FCustomNavRegionUpdateRequest Clear =
		FCustomNavRuntimeTestScene::MakeUpdate(ChangingKey, Region.Geometry, Obstacle);

	FCustomNavRuntimePathClient FirstChanging(Runtime, ChangingPath);
	FCustomNavRuntimePathClient SecondChanging(Runtime, ChangingPath);
	FCustomNavRuntimePathClient Stable(Runtime, StablePath);
	TestTrue(TEXT("The clients started"), FirstChanging.Start() && SecondChanging.Start() && Stable.Start());
	for (int32 Index = 0; Index < NumUpdates; ++Index)
	{
		const bool bIsBlocking = Index % 2 == 0;
		const FCustomNavRequestHandle Update =
			Env.TestAccepted(TEXT("Update"), Runtime.SubmitUpdate(bIsBlocking ? Block : Clear));
		Env.TestBuild(TEXT("Update"), Env.WaitForBuild(TEXT("Update"), Update), ECustomNavBuildStatus::Success, true);
	}
	FirstChanging.Join();
	SecondChanging.Join();
	Stable.Join();

	FirstChanging.TestResults(*this, TEXT("First client"));
	SecondChanging.TestResults(*this, TEXT("Second client"));
	Stable.TestResults(*this, TEXT("Client of the stable region"));
	TestEqual(TEXT("The stable region answered every query"), Stable.GetNumRoutes(), Stable.GetNumQueries());
	AddInfo(FString::Printf(TEXT("The changing region answered %d and %d queries"), FirstChanging.GetNumRoutes(),
		SecondChanging.GetNumRoutes()));
	Env.TestNothingHeld(TEXT("After the clients ended"));
	return true;
}

#endif
