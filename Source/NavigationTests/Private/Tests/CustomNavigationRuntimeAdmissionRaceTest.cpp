#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeAdmissionRaceTest, "CustomNavigation.Runtime.AdmissionRace", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeAdmissionRaceTest::RunTest(const FString& Parameters)
{
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("AdmissionRace"));
	FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.BuildRegion(Region).IsValid())
	{
		return false;
	}

	const FBox OldEdit = FCustomNavRuntimeTestScene::MakeRouteObstacle(Center);
	FCustomNavRegionUpdateRequest Update = FCustomNavRuntimeTestScene::MakeUpdate(Key, Region.Geometry, OldEdit);
	Update.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(OldEdit));
	const FBox ReplacementEdit =
		FCustomNavRuntimeTestScene::MakeObstacleBounds(FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 1)));
	Region.Geometry.Add(FCustomNavRuntimeTestScene::MakeBox(ReplacementEdit));
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	Env.GetGate().ReplaceRegionOnNextGridCapture(Runtime, Region);
	Env.TestRefused(TEXT("A patch cannot cross the grid replacement"), Runtime.SubmitUpdate(Update),
		ECustomNavSubmitStatus::UnknownRegion);

	const FCustomNavRequestHandle Replacement = Env.GetGate().GetReplacementHandle();
	if (!TestTrue(TEXT("Replacement accepted during admission"), Replacement.IsValid()))
	{
		return false;
	}
	Env.TestBuild(
		TEXT("Replacement"), Env.WaitForBuild(TEXT("Replacement"), Replacement), ECustomNavBuildStatus::Success, true);
	Env.TestMatchesFreshBuild(TEXT("Replacement contains only its own geometry"), Region);
	return true;
}

#endif
