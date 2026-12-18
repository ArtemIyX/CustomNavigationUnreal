// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Tests/CustomNavigationSpatialTestClient.h"
#include "Tests/CustomNavigationSpatialTestQueries.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// A Detour allocation that fails while a query sets up is QueryFailed on the mesh's revision, and the next query recovers
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavSpatialQueryFailedTest,
	"CustomNavigation.Runtime.SpatialQueries.QueryFailed", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavSpatialQueryFailedTest::RunTest(const FString& Parameters)
{
	// Two pools (object plus three arrays each) and one open list (object plus heap).
	constexpr int32 NumInitAllocations = 10;
	const FVector Center(0.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("SpatialQueryFailed"));
	const FCustomNavSpatialTestQueries Queries(Key, Center);
	for (int32 Allocation = 0; Allocation < NumInitAllocations; ++Allocation)
	{
		// One worker, so the retry runs on the query object whose setup failed.
		FCustomNavRuntimeTestEnv RaycastEnv(*this);
		FCustomNavRuntimeTestEnv SearchEnv(*this);
		const FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
		if (!RaycastEnv.InitSerial() || !SearchEnv.InitSerial())
		{
			return false;
		}
		const FCustomNavRegionMeshPtr RaycastMesh = RaycastEnv.BuildRegion(Region);
		const FCustomNavRegionMeshPtr SearchMesh = SearchEnv.BuildRegion(Region);
		if (!RaycastMesh.IsValid() || !SearchMesh.IsValid())
		{
			return false;
		}
		const FCustomNavSpatialTestClient Raycasts(*this, RaycastEnv.GetRuntime());
		const FString Raycast = FString::Printf(TEXT("Raycast with Detour allocation %d failing"), Allocation);
		RaycastEnv.GetGate().FailDetourAllocationOnNextQuery(Allocation);
		const FCustomNavRaycastResult FailedRay = Raycasts.Raycast(Raycast, Queries.Raycast);
		TestEqual(*Raycast, FailedRay.Status, ECustomNavQueryStatus::QueryFailed);
		TestTrue(TEXT("The failed raycast names its revision"), FailedRay.Revision == RaycastMesh->Revision);
		TestEqual(TEXT("The next raycast recovers"), Raycasts.Raycast(TEXT("Raycast retry"), Queries.Raycast).Status,
			ECustomNavQueryStatus::Success);

		const FCustomNavSpatialTestClient Searches(*this, SearchEnv.GetRuntime());
		const FString Search = FString::Printf(TEXT("Search with Detour allocation %d failing"), Allocation);
		SearchEnv.GetGate().FailDetourAllocationOnNextQuery(Allocation);
		const FCustomNavReachabilityResult FailedSearch = Searches.FindReachable(Search, Queries.Reachability);
		TestEqual(*Search, FailedSearch.Status, ECustomNavQueryStatus::QueryFailed);
		TestTrue(TEXT("The failed search names its revision"), FailedSearch.Revision == SearchMesh->Revision);
		TestTrue(TEXT("The failed search found nothing"), FailedSearch.Polygons.IsEmpty());
		TestEqual(TEXT("The next search recovers"),
			Searches.FindReachable(TEXT("Search retry"), Queries.Reachability).Status, ECustomNavQueryStatus::Success);
	}
	return true;
}

#endif
