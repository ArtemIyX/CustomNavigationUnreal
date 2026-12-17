// Created by Stalker7274

#include "Tests/CustomNavigationSpatialTestQueries.h"
#include "Tests/CustomNavigationSpatialTestScene.h"
#include "Tests/CustomNavigationTileTestEnv.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavSpatialTestQueries::FCustomNavSpatialTestQueries(const FCustomNavRegionKey& Key, const FVector& Center)
	: Projection(FCustomNavSpatialTestScene::MakeProjection(
		  Key, FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0))))
	, Raycast(
		  FCustomNavSpatialTestScene::MakeRaycast(Key, FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0)),
			  FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 0))))
	, Reachability(FCustomNavSpatialTestScene::MakeReachability(
		  Key, FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0)), Budget))
{
}

#endif
