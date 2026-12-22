#include "Tests/CustomNavigationRuntimeBurst.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTileScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeTileReplaceDuringAdmissionTest,
	"CustomNavigation.Runtime.TileReplaceDuringAdmission", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileReplaceDuringAdmissionTest::RunTest(const FString& Parameters)
{
	const FVector Center = FVector::ZeroVector;
	const FVector ReplacementCenter(10000.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("TileReplaceDuringAdmission"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center)))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey Tile = FCustomNavRuntimeTileScene::MakeKey(
		Runtime, FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center), FIntPoint(0, 0));
	Env.GetGate().ReplaceRegionOnNextGeometryPrepared(
		Runtime, FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, ReplacementCenter));
	const FCustomNavSubmitResult ReplacedLoad = Runtime.SubmitTileLoad(FCustomNavRuntimeTileScene::MakeLoad(
		Tile, FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(Center)));
	Env.TestRefused(
		TEXT("A load captured before grid replacement"), ReplacedLoad, ECustomNavSubmitStatus::UnknownRegion);
	const FCustomNavRequestHandle Replacement = Env.GetGate().GetReplacementHandle();
	if (!TestTrue(TEXT("Region replacement accepted"), Replacement.IsValid()))
	{
		return false;
	}
	const FCustomNavBuildCompletion ReplacementCompletion = Env.WaitForBuild(TEXT("Replacement"), Replacement);
	TestEqual(TEXT("Replacement starts unloaded"), ReplacementCompletion.Status, ECustomNavBuildStatus::NoGeometry);
	if (ReplacedLoad.IsAccepted())
	{
		static_cast<void>(Env.WaitForTile(TEXT("Unexpected accepted load"), ReplacedLoad.Handle));
	}
	TestFalse(TEXT("No old mesh may publish in replacement grid"), Runtime.GetCurrentMesh(Key).IsValid());
	TestTrue(TEXT("Correct replacement geometry can load"),
		Env.LoadTile(FCustomNavRuntimeTileScene::MakeLoad(
			FCustomNavRuntimeTileScene::MakeKey(
				Runtime, FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, ReplacementCenter), Tile.Coord),
			FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(ReplacementCenter)))
			!= 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeTilePendingUnloadGenerationTest,
	"CustomNavigation.Runtime.TilePendingUnloadGeneration", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTilePendingUnloadGenerationTest::RunTest(const FString& Parameters)
{
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("TilePendingUnloadGeneration"));
	const FCustomNavRegionKey BlockerKey(TEXT("TilePendingUnloadBlocker"));
	const FCustomNavRuntimeTileScene::FGeometry Geometry = FCustomNavRuntimeTestScene::MakeFloor(Center);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init() || !Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center))
		|| !Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(BlockerKey, Center)))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey Tile = FCustomNavRuntimeTileScene::MakeKey(
		Runtime, FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center), FIntPoint(0, 0));
	const FCustomNavTileKey BlockerTile = FCustomNavRuntimeTileScene::MakeKey(
		Runtime, FCustomNavRuntimeTileScene::MakeStreamingRegion(BlockerKey, Center), FIntPoint(0, 0));
	Env.GetGate().HoldBake(BlockerKey, BlockerTile.Coord);
	const FCustomNavRequestHandle BlockerHandle = Env.TestAccepted(TEXT("Blocker"),
		Runtime.SubmitTileLoad(
			FCustomNavRuntimeTileScene::MakeLoad(BlockerTile, FCustomNavRuntimeTileScene::FirstInput, Geometry)));
	TestTrue(TEXT("Builder held by another region"), Env.GetGate().WaitForHeldBake());
	const FCustomNavSubmitResult Load = Runtime.SubmitTileLoad(
		FCustomNavRuntimeTileScene::MakeLoad(Tile, FCustomNavRuntimeTileScene::FirstInput, Geometry));
	const FCustomNavRequestHandle LoadHandle = Env.TestAccepted(TEXT("Unpublished load"), Load);
	const FCustomNavTileUnloadRequest Unload = FCustomNavRuntimeTileScene::MakeUnload(Tile, Load.Generation);
	const FCustomNavRequestHandle UnloadHandle =
		Env.TestAccepted(TEXT("Unload unpublished tile"), Runtime.SubmitTileUnload(Unload));
	const FCustomNavSubmitResult WrongGeneration =
		Runtime.SubmitTileUnload(FCustomNavRuntimeTileScene::MakeUnload(Tile, Load.Generation + 1));
	Env.TestRefused(
		TEXT("Wrong generation cannot join a pending unload"), WrongGeneration, ECustomNavSubmitStatus::StaleRevision);
	const FCustomNavSubmitResult Duplicate = Runtime.SubmitTileUnload(Unload);
	const FCustomNavRequestHandle DuplicateHandle = Env.TestAccepted(TEXT("Same-generation unload"), Duplicate);
	TestEqual(TEXT("Correct duplicate names unloading generation"), Duplicate.Generation, Load.Generation);
	Env.GetGate().ReleaseBakes();
	const FCustomNavTileCompletion Blocker = Env.WaitForTile(TEXT("Blocker"), BlockerHandle);
	Env.TestTile(TEXT("Blocker"), Blocker, ECustomNavBuildStatus::Success);
	Env.TestTile(TEXT("Superseded load"), Env.WaitForTile(TEXT("Superseded load"), LoadHandle),
		ECustomNavBuildStatus::Superseded);
	const TArray<FCustomNavRequestHandle> Handles = {UnloadHandle, DuplicateHandle};
	const TArray<FCustomNavTileCompletion> Completions = Env.WaitForTiles(TEXT("Unload completions"), Handles);
	FCustomNavRuntimeBurst::TestOneResultEach(*this, TEXT("Unload completions"), Handles, Completions);
	for (const FCustomNavTileCompletion& Completion : Completions)
	{
		Env.TestTile(TEXT("Unloaded"), Completion, ECustomNavBuildStatus::NoGeometry);
		TestEqual(TEXT("Unload completion names actual generation"), Completion.Generation, Load.Generation);
	}
	if (WrongGeneration.IsAccepted())
	{
		static_cast<void>(Env.WaitForTile(TEXT("Unexpected duplicate"), WrongGeneration.Handle));
	}
	const FCustomNavTileCompletion NoOp =
		Env.UnloadTile(FCustomNavRuntimeTileScene::MakeUnload(Tile, Load.Generation + 1));
	Env.TestTile(TEXT("Unknown in-range unload is still a no-op"), NoOp, ECustomNavBuildStatus::Success);

	const FCustomNavTileLoadRequest Reload =
		FCustomNavRuntimeTileScene::MakeLoad(Tile, FCustomNavRuntimeTileScene::FirstInput, Geometry);
	const uint64 ReloadedGeneration = Env.LoadTile(Reload);
	TestTrue(TEXT("Reload gets a new generation"), ReloadedGeneration != 0 && ReloadedGeneration != Load.Generation);
	Env.GetGate().HoldBake(BlockerKey, BlockerTile.Coord);
	const FCustomNavTileLoadRequest BlockerInput =
		FCustomNavRuntimeTileScene::MakeLoad(BlockerTile, FCustomNavRuntimeTileScene::FirstInput + 1, Geometry);
	const FCustomNavRequestHandle BlockerUpdate = Env.TestAccepted(TEXT("Blocker update"),
		Runtime.SubmitTileUpdate(FCustomNavRuntimeTileScene::MakeUpdate(BlockerInput, Blocker.Generation)));
	TestTrue(TEXT("Builder held again"), Env.GetGate().WaitForHeldBake());
	const FCustomNavRequestHandle CancelledUnload = Env.TestAccepted(TEXT("Unload reloaded tile"),
		Runtime.SubmitTileUnload(FCustomNavRuntimeTileScene::MakeUnload(Tile, ReloadedGeneration)));
	const FCustomNavSubmitResult StaleUnload =
		Runtime.SubmitTileUnload(FCustomNavRuntimeTileScene::MakeUnload(Tile, Load.Generation));
	Env.TestRefused(
		TEXT("Previous generation cannot keep new unload alive"), StaleUnload, ECustomNavSubmitStatus::StaleRevision);
	TestTrue(TEXT("Cancel the only valid pending unload"), Runtime.Cancel(CancelledUnload));
	const FCustomNavSubmitResult Restored = Runtime.SubmitTileLoad(Reload);
	const FCustomNavRequestHandle RestoredHandle = Env.TestAccepted(TEXT("Join rollback"), Restored);
	TestEqual(TEXT("Rollback preserves loaded generation"), Restored.Generation, ReloadedGeneration);
	Env.GetGate().ReleaseBakes();
	Env.TestTile(
		TEXT("Blocker update"), Env.WaitForTile(TEXT("Blocker update"), BlockerUpdate), ECustomNavBuildStatus::Success);
	Env.TestTile(TEXT("Cancelled unload"), Env.WaitForTile(TEXT("Cancelled unload"), CancelledUnload),
		ECustomNavBuildStatus::Cancelled);
	Env.TestTile(
		TEXT("Restored tile"), Env.WaitForTile(TEXT("Restored tile"), RestoredHandle), ECustomNavBuildStatus::Success);
	if (StaleUnload.IsAccepted())
	{
		static_cast<void>(Env.WaitForTile(TEXT("Unexpected stale unload"), StaleUnload.Handle));
	}
	const FCustomNavRegionMeshPtr RestoredMesh = Runtime.GetCurrentMesh(Key);
	const FCustomNavTileInfo* const RestoredInfo =
		RestoredMesh.IsValid() ? RestoredMesh->FindTile(Tile.Coord) : nullptr;
	TestTrue(TEXT("Cancelled unload restores the original tile"),
		RestoredInfo != nullptr && RestoredInfo->Generation == ReloadedGeneration);
	return true;
}

#endif
