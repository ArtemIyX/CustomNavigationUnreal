#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTileScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeTileRuntimeReplacementTest,
	"CustomNavigation.Runtime.TileRuntimeReplacement", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileRuntimeReplacementTest::RunTest(const FString& Parameters)
{
	const FVector OldCenter = FVector::ZeroVector;
	const FVector NewCenter(FCustomNavTileTestEnv::TileSize / 2.0, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("TileRuntimeReplacement"));
	const FCustomNavRegionBuildRequest OldRegion = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, OldCenter);
	const FCustomNavRegionBuildRequest NewRegion = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, NewCenter);
	FCustomNavRuntimeTestEnv OldEnv(*this);
	if (!OldEnv.Init())
	{
		return false;
	}
	FCustomNavRuntime& OldRuntime = OldEnv.GetRuntime();
	const FCustomNavSubmitResult OldSetup = OldRuntime.SubmitRegion(OldRegion);
	OldEnv.TestBuild(TEXT("Old setup"),
		OldEnv.WaitForBuild(TEXT("Old setup"), OldEnv.TestAccepted(TEXT("Old setup"), OldSetup)),
		ECustomNavBuildStatus::NoGeometry, true);
	const FCustomNavTileLoadRequest OldLoad = FCustomNavRuntimeTileScene::MakeLoad(
		FCustomNavRuntimeTileScene::MakeKey(OldRuntime, OldRegion, FIntPoint(0, 0)),
		FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(OldCenter));
	const uint64 OldGeneration = OldEnv.LoadTile(OldLoad);
	if (!TestTrue(TEXT("Old tile loaded"), OldGeneration != 0))
	{
		return false;
	}
	OldRuntime.Shutdown();

	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavSubmitResult NewSetup = Runtime.SubmitRegion(NewRegion);
	Env.TestBuild(TEXT("New setup"), Env.WaitForBuild(TEXT("New setup"), Env.TestAccepted(TEXT("New setup"), NewSetup)),
		ECustomNavBuildStatus::NoGeometry, true);
	TestEqual(TEXT("Local mesh revisions repeat"), NewSetup.Revision, OldSetup.Revision);
	TestTrue(TEXT("Grid identities are distinct"), NewSetup.GridRevision != OldSetup.GridRevision);
	const FCustomNavTileKey NewKey = FCustomNavRuntimeTileScene::MakeKey(Runtime, NewRegion, OldLoad.Key.Coord);
	TestTrue(TEXT("Keys differ even when coordinates and caller frame repeat"), NewKey != OldLoad.Key);
	const TSet<FCustomNavTileKey> Keys = {NewKey, OldLoad.Key};
	TestEqual(TEXT("Both identities survive hashing"), Keys.Num(), 2);

	Env.TestRefused(
		TEXT("A delayed old load is refused"), Runtime.SubmitTileLoad(OldLoad), ECustomNavSubmitStatus::UnknownRegion);
	const FCustomNavTileLoadRequest NewLoad = FCustomNavRuntimeTileScene::MakeLoad(
		NewKey, FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(NewCenter));
	const uint64 NewGeneration = Env.LoadTile(NewLoad);
	TestEqual(TEXT("Tile generations repeat across runtimes"), NewGeneration, OldGeneration);
	const FCustomNavRegionMeshPtr Mesh = Runtime.GetCurrentMesh(Key);
	FCustomNavTileUpdateRequest OldUpdate = FCustomNavRuntimeTileScene::MakeUpdate(OldLoad, OldGeneration);
	++OldUpdate.InputRevision;
	Env.TestRefused(TEXT("An old update cannot target the matching generation"), Runtime.SubmitTileUpdate(OldUpdate),
		ECustomNavSubmitStatus::UnknownRegion);
	Env.TestRefused(TEXT("An old unload cannot target the matching generation"),
		Runtime.SubmitTileUnload(FCustomNavRuntimeTileScene::MakeUnload(OldLoad.Key, OldGeneration)),
		ECustomNavSubmitStatus::UnknownRegion);
	TestTrue(TEXT("Fresh mesh is untouched"), Mesh.IsValid() && Runtime.GetCurrentMesh(Key) == Mesh);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeTileExpectedGridTest, "CustomNavigation.Runtime.TileExpectedGrid", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeTileExpectedGridTest::RunTest(const FString& Parameters)
{
	const FVector Center = FVector::ZeroVector;
	const FVector ReplacementCenter(FCustomNavTileTestEnv::TileSize, 0.0, 0.0);
	const FCustomNavRegionKey Key(TEXT("TileExpectedGrid"));
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavSubmitResult Setup =
		Runtime.SubmitRegion(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center));
	Env.TestBuild(TEXT("Setup"), Env.WaitForBuild(TEXT("Setup"), Env.TestAccepted(TEXT("Setup"), Setup)),
		ECustomNavBuildStatus::NoGeometry, true);
	FCustomNavTileResolveRequest Request;
	Request.Region = Key;
	Request.Point = Center;
	Request.ExpectedGridRevision = Setup.GridRevision;
	const FCustomNavTileResolveResult Original = Runtime.ResolveTile(Request);
	TestTrue(TEXT("Lookup against captured grid"), Original.IsResolved());

	const FCustomNavSubmitResult Replacement =
		Runtime.SubmitRegion(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, ReplacementCenter));
	Env.TestBuild(TEXT("Replacement"),
		Env.WaitForBuild(TEXT("Replacement"), Env.TestAccepted(TEXT("Replacement"), Replacement)),
		ECustomNavBuildStatus::NoGeometry, true);
	const FCustomNavTileResolveResult Stale = Runtime.ResolveTile(Request);
	TestEqual(
		TEXT("Delayed lookup refuses the replacement grid"), Stale.Status, ECustomNavTileResolveStatus::UnknownRegion);
	TestEqual(TEXT("A refused lookup has no grid identity"), Stale.Key.GridRevision, uint64(0));
	Request.ExpectedGridRevision.Reset();
	const FCustomNavTileResolveResult Current = Runtime.ResolveTile(Request);
	TestTrue(TEXT("Latest-grid lookup remains available"), Current.IsResolved());
	TestTrue(TEXT("Latest-grid key is distinct"), Current.Key != Original.Key);
	Request.ExpectedGridRevision = Replacement.GridRevision;
	TestTrue(
		TEXT("Lookup using fresh expected grid returns current key"), Runtime.ResolveTile(Request).Key == Current.Key);

	const FCustomNavTileLoadRequest Load = FCustomNavRuntimeTileScene::MakeLoad(
		Current.Key, FCustomNavRuntimeTileScene::FirstInput, FCustomNavRuntimeTestScene::MakeFloor(ReplacementCenter));
	TestTrue(TEXT("Latest-grid tile loads"), Env.LoadTile(Load) != 0);
	TestTrue(TEXT("Expected grid survives mesh publication"), Runtime.ResolveTile(Request).Key == Current.Key);

	FCustomNavRegionBuildRequest Invalid = FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center);
	Invalid.Geometry = FCustomNavRuntimeTestScene::MakeFloor(Center);
	const FCustomNavSubmitResult RejectedSetup = Runtime.SubmitRegion(Invalid);
	Env.TestRefused(TEXT("Malformed replacement setup"), RejectedSetup, ECustomNavSubmitStatus::InvalidInput);
	TestEqual(TEXT("Refused setup has no grid identity"), RejectedSetup.GridRevision, uint64(0));
	Request.ExpectedGridRevision = RejectedSetup.GridRevision;
	TestEqual(TEXT("Refused setup cannot qualify a lookup"), Runtime.ResolveTile(Request).Status,
		ECustomNavTileResolveStatus::UnknownRegion);
	Request.ExpectedGridRevision = Replacement.GridRevision;
	TestTrue(TEXT("Refused setup leaves the current grid intact"), Runtime.ResolveTile(Request).Key == Current.Key);
	return true;
}

#endif
