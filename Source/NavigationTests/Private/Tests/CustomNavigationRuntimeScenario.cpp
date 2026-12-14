// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeScenario.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavRuntimeScenario::FCustomNavRuntimeScenario(FAutomationTestBase& InTest)
	: Test(InTest)
{
}

uint32 FCustomNavRuntimeScenario::Run()
{
	FCustomNavRuntimeTestEnv Env(Test);
	if (Env.Init())
	{
		BuildAndEdit(Env);
		Report.bHasUsedGameThread = IsInGameThread() || Env.GetGate().HasUsedGameThread();
		Report.bIsFinished = true;
	}
	return 0;
}

void FCustomNavRuntimeScenario::BuildAndEdit(const FCustomNavRuntimeTestEnv& Env)
{
	const FVector Center(300.0, -700.0, 50.0);
	const FCustomNavRegionKey Key(TEXT("Scenario"));
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	const FCustomNavRequestHandle Build = Env.TestAccepted(TEXT("Build"), Runtime.SubmitRegion(Region));
	Report.Build = Env.WaitForBuild(TEXT("Build"), Build);
	Report.NumTilesBuilt = Env.GetGate().GetBakes().Num();

	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	Report.PathRequest = Path.Request;
	Report.PathBeforeUpdate = Env.FindPath(TEXT("Path before the update"), Path);

	Report.Obstacle = FCustomNavRuntimeTestScene::MakeRouteObstacle(Center);
	FCustomNavRuntimeTestScene::FGeometry Geometry = Region.Geometry;
	Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(Report.Obstacle));
	const FCustomNavRequestHandle Update = Env.TestAccepted(
		TEXT("Update"), Runtime.SubmitUpdate(FCustomNavRuntimeTestScene::MakeUpdate(Key, Geometry, Report.Obstacle)));
	Report.Update = Env.WaitForBuild(TEXT("Update"), Update);
	Report.NumTilesRebuilt = Env.GetGate().GetBakes().Num() - Report.NumTilesBuilt;
	Report.PathAfterUpdate = Env.FindPath(TEXT("Path after the update"), Path);
}

#endif
