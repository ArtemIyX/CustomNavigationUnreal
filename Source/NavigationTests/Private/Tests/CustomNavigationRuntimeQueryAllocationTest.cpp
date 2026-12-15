#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeQueryAllocationTest, "CustomNavigation.Runtime.QueryAllocation", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeQueryAllocationTest::RunTest(const FString& Parameters)
{
	// Two pools (object plus three arrays each) and one open list (object plus heap).
	constexpr int32 NumInitAllocations = 10;
	const FCustomNavRegionKey Key(TEXT("QueryAllocation"));
	const FVector Center = FVector::ZeroVector;
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	for (int32 Allocation = 0; Allocation < NumInitAllocations; ++Allocation)
	{
		FCustomNavRuntimeTestEnv Env(*this);
		if (!Env.Init() || !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)).IsValid())
		{
			return false;
		}
		const FString What = FString::Printf(TEXT("Detour allocation %d"), Allocation);
		Env.GetGate().FailDetourAllocationOnNextQuery(Allocation);
		TestEqual(*What, Env.FindPath(What, Path).Status, ECustomNavPathStatus::QueryFailed);
		TestEqual(
			TEXT("The next query recovers"), Env.FindPath(TEXT("Retry"), Path).Status, ECustomNavPathStatus::Complete);
	}
	return true;
}

#endif
