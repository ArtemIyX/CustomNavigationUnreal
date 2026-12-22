#include "Tests/CustomNavigationResidencyTestScene.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationTileGeometryTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileGeometryBudgetTest, "CustomNavigation.TileGeometry.Budget", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavTileGeometryBudgetTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("RegistryBudget"));
	const uint64 Undeclared = FCustomNavTileGeometryTestScene::Undeclared;
	const FCustomNavRegionBuildRequest Region = FCustomNavTileGeometryTestScene::MakeRegion(Key);
	const TArray<FCustomNavGeometryChunkPtr> Chunks = FCustomNavResidencyTestScene::MakeFloor(
		FCustomNavTileGeometryTestScene::GetOrigin(), FCustomNavResidencyTestScene::West)
														  .Geometry;
	int64 ChunkBytes = 0;
	for (const FCustomNavGeometryChunkPtr& Chunk : Chunks)
	{
		ChunkBytes += static_cast<int64>(Chunk->GetRetainedSize()) + sizeof(FCustomNavGeometryChunkPtr);
	}
	FCustomNavRuntimeConfig Config;
	Config.MaxGeometryBytes = 2 * ChunkBytes;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config) || !Env.SetUpStreaming(Region))
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	const FCustomNavTileKey West =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	const FCustomNavTileKey Middle =
		FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::Middle);
	FCustomNavTileGeometryRequest First = FCustomNavTileGeometryTestScene::MakeFloor(West, Undeclared);
	First.Geometry = Chunks;
	const uint64 Revision =
		FCustomNavTileGeometryTestScene::Apply(Env, TEXT("First declaration"), First, ECustomNavBuildStatus::Success);
	if (!TestTrue(TEXT("First declaration has a revision"), Revision != Undeclared))
	{
		return false;
	}
	const int64 ReservedBytes = Runtime.GetStats().GeometryBytes;
	TestTrue(TEXT("Budget includes bounds storage"), ReservedBytes > ChunkBytes);
	TestTrue(TEXT("The charge fits the limit"), ReservedBytes <= Config.MaxGeometryBytes);

	FCustomNavTileGeometryRequest Second = First;
	Second.Key = Middle;
	Env.TestRefused(TEXT("A second declaration including its bounds does not fit"), Runtime.SubmitTileGeometry(Second),
		ECustomNavSubmitStatus::QueueFull);
	TestEqual(TEXT("Refused declaration holds no reservation"), Runtime.GetStats().GeometryBytes, ReservedBytes);
	TestEqual(TEXT("Refused declaration has no input revision"),
		FCustomNavTileGeometryTestScene::GetInputRevision(Runtime, Middle), Undeclared);
	FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Withdraw the first"),
		FCustomNavTileGeometryTestScene::MakeWithdrawal(West, Revision), ECustomNavBuildStatus::Success);
	TestTrue(TEXT("Withdrawal reclaims bounds and input"), Env.WaitForGeometryRelease(TEXT("Withdrawn bounds")));
	TestTrue(TEXT("The second now fits"),
		FCustomNavTileGeometryTestScene::Apply(Env, TEXT("Second declaration"), Second, ECustomNavBuildStatus::Success)
			!= Undeclared);
	TestTrue(TEXT("Remove region"), Runtime.RemoveRegion(Key));
	TestTrue(
		TEXT("Removal releases the remaining declaration"), Env.WaitForGeometryRelease(TEXT("Removed declaration")));
	Env.TestNothingHeld(TEXT("After removal"));

	if (!Env.SetUpStreaming(Region))
	{
		return false;
	}
	First.Key = FCustomNavTileGeometryTestScene::MakeKey(Runtime, Key, FCustomNavResidencyTestScene::West);
	Env.GetGate().ReplaceRegionOnNextGeometryPrepared(Runtime, Region);
	Env.TestRefused(TEXT("A declaration prepared for a replaced grid"), Runtime.SubmitTileGeometry(First),
		ECustomNavSubmitStatus::UnknownRegion);
	const FCustomNavRequestHandle Replacement = Env.GetGate().GetReplacementHandle();
	Env.TestBuild(TEXT("Replacement setup"), Env.WaitForBuild(TEXT("Replacement setup"), Replacement),
		ECustomNavBuildStatus::NoGeometry, true);
	Env.TestNothingHeld(TEXT("After preparation was superseded"));

	FCustomNavRuntimeConfig Tiny;
	Tiny.MaxGeometryBytes = ChunkBytes;
	FCustomNavRuntimeTestEnv TinyEnv(*this);
	if (!TinyEnv.Init(Tiny) || !TinyEnv.SetUpStreaming(Region))
	{
		return false;
	}
	First.Key = FCustomNavTileGeometryTestScene::MakeKey(TinyEnv.GetRuntime(), Key, FCustomNavResidencyTestScene::West);
	const FCustomNavSubmitResult TooLarge = TinyEnv.GetRuntime().SubmitTileGeometry(First);
	TinyEnv.TestRefused(
		TEXT("A declaration with bounds that can never fit"), TooLarge, ECustomNavSubmitStatus::InvalidInput);
	TestTrue(TEXT("Oversized input diagnostic"),
		TooLarge.Diagnostics.Contains(ECustomNavDiagnosticCode::SubmissionTooLarge));
	TinyEnv.TestNothingHeld(TEXT("After oversized input"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavTileContributorMemoryTest, "CustomNavigation.TileGeometry.ContributorMemory",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavTileContributorMemoryTest::RunTest(const FString& Parameters)
{
	FCustomNavRegionMesh Mesh;
	Mesh.Tiles.AddDefaulted();
	const SIZE_T Before = Mesh.GetAllocatedSize();
	constexpr int32 NumContributors = 16;
	TArray<FCustomNavTileContributor>& Contributors = Mesh.Tiles[0].InputContributors;
	Contributors.AddDefaulted(NumContributors);
	TestEqual(TEXT("Mesh accounts for the complete nested contributor allocation"), Mesh.GetAllocatedSize() - Before,
		Contributors.GetAllocatedSize());
	return true;
}

#endif
