#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTileScene.h"
#include "Query/CustomNavigationDetourMesh.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeTileResidencyModeTest,
	"CustomNavigation.Runtime.TileResidencyModeSwitch", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileResidencyModeTest::RunTest(const FString& Parameters)
{
	const FIntPoint& West = FCustomNavResidencyTestScene::West;
	const FIntPoint& Middle = FCustomNavResidencyTestScene::Middle;
	const FIntPoint& East = FCustomNavResidencyTestScene::East;
	const FVector Origin = FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
	const FCustomNavRegionKey Key(TEXT("TileResidencyModeSwitch"));
	constexpr int64 RetainedMeshLimit = 1;
	constexpr uint64 StreamingInputRevision = 7;
	FCustomNavRuntimeConfig Config;
	Config.MaxRetainedMeshBytes = RetainedMeshLimit;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavRegionBuildRequest CallerDriven =
		FCustomNavResidencyTestScene::MakeRegion(Key, Origin, FCustomNavResidencyTestScene::RowSize);
	FCustomNavRegionBuildRequest Streaming = CallerDriven;
	Streaming.Mode = ECustomNavRegionMode::Streaming;
	Env.TestRefused(TEXT("Contradictory modes"), Runtime.SubmitRegion(Streaming), ECustomNavSubmitStatus::InvalidInput);
	Streaming.Residency = ECustomNavTileResidency::AllTiles;

	static_cast<void>(Env.BuildRegion(CallerDriven));
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Caller-driven load"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West, Middle, East}, {West}),
		ECustomNavBuildStatus::Success);
	FCustomNavRegionMeshPtr RegionMesh = Runtime.GetCurrentMesh(Key);
	if (!TestTrue(TEXT("Caller-driven native mesh"), RegionMesh.IsValid() && RegionMesh->DetourMesh.IsValid()))
	{
		return false;
	}
	FCustomNavDetourMeshPtr Native = RegionMesh->DetourMesh;
	const int64 NativeBytes = static_cast<int64>(Native->GetAllocatedSize());
	RegionMesh.Reset();

	if (!Env.SetUpStreaming(Streaming))
	{
		return false;
	}
	TestEqual(TEXT("Caller-driven residency released"), Runtime.GetStats().NumResidentTiles, 0);
	TestEqual(TEXT("Native snapshot remains accounted"), Runtime.GetStats().RetainedMeshBytes, NativeBytes);
	const FCustomNavTileLoadRequest Load =
		FCustomNavRuntimeTileScene::MakeLoad(FCustomNavRuntimeTileScene::MakeKey(Runtime, Streaming, West),
			StreamingInputRevision, FCustomNavResidencyTestScene::MakeFloor(Origin, West).Geometry);
	Env.TestRefused(TEXT("Streaming load under retained pressure"), Runtime.SubmitTileLoad(Load),
		ECustomNavSubmitStatus::QueueFull);
	Env.TestRefused(TEXT("Caller-driven API on streaming region"),
		Runtime.SubmitTileResidency(FCustomNavResidencyTestScene::MakeRequest(Key)),
		ECustomNavSubmitStatus::InvalidInput);
	Native.Reset();
	TestTrue(TEXT("Old native snapshot released"), FCustomNavResidencyTestScene::WaitForRetainedMeshes(Runtime));
	const uint64 Generation = Env.LoadTile(Load);
	TestTrue(TEXT("Streaming load succeeds"), Generation != 0);
	RegionMesh = Runtime.GetCurrentMesh(Key);
	const FCustomNavTileInfo* const Info = RegionMesh.IsValid() ? RegionMesh->FindTile(West) : nullptr;
	TestTrue(TEXT("Streaming tile metadata matches request"),
		Info != nullptr && Info->Generation == Generation && Info->InputRevision == Load.InputRevision);
	RegionMesh.Reset();

	static_cast<void>(Env.BuildRegion(CallerDriven));
	TestTrue(TEXT("Streaming geometry released on switch"), Env.WaitForGeometryRelease(TEXT("Switch back")));
	FCustomNavTileLoadRequest CallerDrivenLoad = Load;
	CallerDrivenLoad.Key = FCustomNavRuntimeTileScene::MakeKey(Runtime, CallerDriven, West);
	Env.TestRefused(TEXT("Streaming API on caller-driven region"), Runtime.SubmitTileLoad(CallerDrivenLoad),
		ECustomNavSubmitStatus::InvalidInput);
	FCustomNavResidencyTestScene::Apply(Env, TEXT("Caller-driven loads after switch"),
		FCustomNavResidencyTestScene::MakeLoad(Key, Origin, {West, Middle, East}, {Middle}),
		ECustomNavBuildStatus::Success);
	FCustomNavResidencyTestScene::TestTiles(
		*this, TEXT("Only caller-driven survivor"), Runtime.GetCurrentMesh(Key), {Middle});
	return true;
}

#endif
