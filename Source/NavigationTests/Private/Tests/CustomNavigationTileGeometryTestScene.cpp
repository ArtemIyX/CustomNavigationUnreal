// Created by Stalker7274

#include "Tests/CustomNavigationTileGeometryTestScene.h"
#include "Data/Struct/CustomNavigationTileState.h"
#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTileScene.h"

#if WITH_DEV_AUTOMATION_TESTS

FVector FCustomNavTileGeometryTestScene::GetOrigin()
{
	return FCustomNavResidencyTestScene::MakeRowOrigin(FVector::ZeroVector);
}

FCustomNavRegionBuildRequest FCustomNavTileGeometryTestScene::MakeRegion(const FCustomNavRegionKey& Key)
{
	FCustomNavRegionBuildRequest Request =
		FCustomNavResidencyTestScene::MakeRegion(Key, GetOrigin(), FCustomNavResidencyTestScene::RowSize);
	Request.Residency = ECustomNavTileResidency::AllTiles;
	Request.Mode = ECustomNavRegionMode::Streaming;
	return Request;
}

FCustomNavTileKey FCustomNavTileGeometryTestScene::MakeKey(
	const FCustomNavRuntime& Runtime, const FCustomNavRegionKey& Key, const FIntPoint& Coord)
{
	return FCustomNavRuntimeTileScene::MakeKey(Runtime, MakeRegion(Key), Coord);
}

FCustomNavTileLoadRequest FCustomNavTileGeometryTestScene::MakeLoad(const FCustomNavTileKey& Key)
{
	FCustomNavTileLoadRequest Request;
	Request.Key = Key;
	Request.Source = ECustomNavTileInputSource::Registry;
	return Request;
}

FCustomNavTileGeometryRequest FCustomNavTileGeometryTestScene::MakeFloor(
	const FCustomNavTileKey& Key, const uint64 ExpectedInputRevision)
{
	FCustomNavTileGeometryRequest Request;
	Request.Key = Key;
	Request.Operation = ECustomNavTileGeometryOperation::SetGeometry;
	Request.ExpectedInputRevision = ExpectedInputRevision;
	Request.Geometry = FCustomNavResidencyTestScene::MakeFloor(GetOrigin(), Key.Coord).Geometry;
	return Request;
}

FCustomNavTileGeometryRequest FCustomNavTileGeometryTestScene::MakeEmpty(
	const FCustomNavTileKey& Key, const uint64 ExpectedInputRevision)
{
	FCustomNavTileGeometryRequest Request;
	Request.Key = Key;
	Request.Operation = ECustomNavTileGeometryOperation::DeclareEmpty;
	Request.ExpectedInputRevision = ExpectedInputRevision;
	return Request;
}

FCustomNavTileGeometryRequest FCustomNavTileGeometryTestScene::MakeWithdrawal(
	const FCustomNavTileKey& Key, const uint64 ExpectedInputRevision)
{
	FCustomNavTileGeometryRequest Request;
	Request.Key = Key;
	Request.Operation = ECustomNavTileGeometryOperation::Withdraw;
	Request.ExpectedInputRevision = ExpectedInputRevision;
	return Request;
}

uint64 FCustomNavTileGeometryTestScene::Apply(const FCustomNavRuntimeTestEnv& Env, const FString& What,
	const FCustomNavTileGeometryRequest& Request, const ECustomNavBuildStatus Expected)
{
	const FCustomNavSubmitResult Result = Env.GetRuntime().SubmitTileGeometry(Request);
	const FCustomNavTileCompletion Completion = Env.WaitForTile(What, Env.TestAccepted(What, Result));
	Env.TestTile(What, Completion, Expected);
	return Completion.InputRevision == Result.InputRevision ? Result.InputRevision : Undeclared;
}

bool FCustomNavTileGeometryTestScene::LoadPaddedWest(
	const FCustomNavRuntimeTestEnv& Env, const FCustomNavRegionKey& Key)
{
	if (!Env.SetUpStreaming(MakeRegion(Key)))
	{
		return false;
	}
	const FCustomNavTileKey West = MakeKey(Env.GetRuntime(), Key, FCustomNavResidencyTestScene::West);
	const FCustomNavTileKey Middle = MakeKey(Env.GetRuntime(), Key, FCustomNavResidencyTestScene::Middle);
	Apply(Env, TEXT("Declare the west floor"), MakeFloor(West, Undeclared), ECustomNavBuildStatus::Success);
	Apply(Env, TEXT("Declare the middle floor"), MakeFloor(Middle, Undeclared), ECustomNavBuildStatus::Success);
	return Env.LoadTile(MakeLoad(West)) != 0;
}

FCustomNavRequestHandle FCustomNavTileGeometryTestScene::HoldChange(
	const FCustomNavRuntimeTestEnv& Env, const FCustomNavTileKey& Key)
{
	Env.GetGate().HoldBake(Key.Region, Key.Coord);
	const FCustomNavSubmitResult Result =
		Env.GetRuntime().SubmitTileGeometry(MakeFloor(Key, GetInputRevision(Env.GetRuntime(), Key)));
	const FCustomNavRequestHandle Handle = Env.TestAccepted(TEXT("Held change"), Result);
	// Without a held bake there is no waiting request to return; the caller's wait reports that.
	return Env.GetGate().WaitForHeldBake() ? Handle : FCustomNavRequestHandle();
}

void FCustomNavTileGeometryTestScene::TestState(FAutomationTestBase& Test, const FCustomNavRuntime& Runtime,
	const FCustomNavTileKey& Key, const ECustomNavTileQueryState Query, const ECustomNavTileGeometryState Geometry)
{
	const FString What = Key.ToString();
	FCustomNavTileState State;
	Test.TestTrue(FString::Printf(TEXT("%s: the tile has a state"), *What), Runtime.GetTileState(Key, State));
	Test.TestEqual(FString::Printf(TEXT("%s: query state"), *What), State.Query, Query);
	Test.TestEqual(FString::Printf(TEXT("%s: geometry state"), *What), State.Geometry, Geometry);
}

void FCustomNavTileGeometryTestScene::TestMissing(FAutomationTestBase& Test, const FCustomNavRuntime& Runtime,
	const FCustomNavTileKey& Key, const TArray<FIntPoint>& Expected)
{
	FCustomNavTileState State;
	const bool bHasState = Runtime.GetTileState(Key, State);
	Test.TestTrue(FString::Printf(TEXT("%s: names exactly the missing coordinates"), *Key.ToString()),
		bHasState && State.MissingInput == Expected);
}

uint64 FCustomNavTileGeometryTestScene::GetInputRevision(const FCustomNavRuntime& Runtime, const FCustomNavTileKey& Key)
{
	FCustomNavTileState State;
	return Runtime.GetTileState(Key, State) ? State.InputRevision : Undeclared;
}

#endif
