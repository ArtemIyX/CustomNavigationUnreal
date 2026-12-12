// Created by Stalker7274

#include "Tests/CustomNavigationTileBuildListener.h"
#include "Tests/CustomNavigationTileBuildTimes.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Data/Struct/CustomNavigationPathRequest.h"
#include "Data/Struct/CustomNavigationPathResult.h"
#include "Geometry/CustomNavigationBoxGeometryProvider.h"
#include "Geometry/CustomNavigationHardcodedProvider.h"
#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileObservedMoveTest, "CustomNavigation.Tiles.ObservedMoveDuringCollection", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileObservedMoveTest::RunTest(const FString& Parameters)
{
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("ObservedMove"), TEXT("Default"));
	const FIntPoint WestTile(0, 0);
	const FIntPoint EastTile(1, 0);
	constexpr double BoxHalfWidth = 100.0;
	constexpr double BoxHalfHeight = FCustomNavTileTestEnv::ObstacleHeight / 2.0;
	const FVector Lift(0.0, 0.0, BoxHalfHeight);
	const FVector West = FCustomNavTileTestEnv::GetTileCenter(Center, WestTile) + Lift;
	const FVector East = FCustomNavTileTestEnv::GetTileCenter(Center, EastTile) + Lift;

	AActor* Owner = Env.GetWorld()->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Blocker actor"), Owner))
	{
		return false;
	}
	UBoxComponent* Box = NewObject<UBoxComponent>(Owner);
	Owner->SetRootComponent(Box);
	Box->SetMobility(EComponentMobility::Movable);
	Box->SetBoxExtent(FVector(BoxHalfWidth, BoxHalfWidth, BoxHalfHeight));
	Box->SetWorldLocation(West);
	Box->RegisterComponent();

	const TSharedRef<FCustomNavBoxGeometryProvider> Provider = MakeShared<FCustomNavBoxGeometryProvider>();
	Provider->SetReportsGeometryChanges(true);
	if (!TestTrue(TEXT("Registered blocker"), Provider->RegisterBox(Box)))
	{
		return false;
	}
	TArray<FBox> InitialChanges;
	Provider->GatherChanges(InitialChanges);
	Subsystem.RegisterGeometryProvider(Provider);
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	const FCustomNavRegionMeshPtr First = Env.BuildRegion(Key, Center);
	if (!First.IsValid())
	{
		return false;
	}

	FCustomNavTileBuildListener Listener(Subsystem, Key);
	const FBox Region = FCustomNavTileTestEnv::MakeRegionBounds(Center);
	const double SeamY = Center.Y;
	Subsystem.InvalidateGeometry(
		FBox(Region.Min, FVector(Region.Max.X, SeamY - FCustomNavTileTestEnv::BorderSize * 2.0, Region.Max.Z)));
	Env.TestDirtyTiles(TEXT("Both southern tiles dirty"), Key, {WestTile, EastTile});
	const uint64 BeforeMove = Subsystem.GetRegionStatus(Key).DesiredRevision;
	Env.Flush();
	Env.RunJobs();
	TestEqual(TEXT("West tile staged without publishing"), Listener.GetNumFinished(), 0);

	// Collection of the east tile observes the move before the owner can poll the provider.
	Box->SetWorldLocation(East);
	Env.Flush();
	Env.RunJobs();
	TestTrue(TEXT("The move superseded the in-progress revision"),
		Subsystem.GetRegionStatus(Key).DesiredRevision > BeforeMove);
	TestEqual(TEXT("The mixed batch never published"), Listener.GetNumFinished(), 0);
	TestNull(TEXT("No current mesh until both affected tiles are rebuilt"), Subsystem.GetPublishedRegion(Key).Get());

	Env.BuildUntilIdle();
	const FCustomNavRegionMeshPtr Rebuilt = Subsystem.GetPublishedRegion(Key);
	if (!TestTrue(TEXT("The revised batch published"), Rebuilt.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("Only the consistent revision published"), Listener.GetNumFinished(), 1);
	Env.TestRebuiltTiles(TEXT("Revised batch"), *Rebuilt, {WestTile, EastTile});
	const FCustomNavRegionKey CleanKey(TEXT("ObservedMoveClean"), TEXT("Default"));
	const FCustomNavRegionMeshPtr Clean = Env.BuildRegion(CleanKey, Center);
	if (!Clean.IsValid())
	{
		return false;
	}
	TestTrue(TEXT("Rebuilt polygon vertices match a clean build"), Rebuilt->PolyVertices == Clean->PolyVertices);
	TestTrue(TEXT("Rebuilt polygon indices match a clean build"), Rebuilt->PolyIndices == Clean->PolyIndices);
	TestTrue(TEXT("Rebuilt detail vertices match a clean build"), Rebuilt->DetailVertices == Clean->DetailVertices);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTilesAllEmptyTest, "CustomNavigation.Tiles.AllEmptyClearsPublication", FCustomNavTileTestEnv::Flags)

bool FCustomNavTilesAllEmptyTest::RunTest(const FString& Parameters)
{
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("AllEmpty"), TEXT("Default"));
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	const FCustomNavRegionMeshPtr First = Env.BuildRegion(Key, Center);
	if (!First.IsValid())
	{
		return false;
	}

	Env.GetProvider().Clear();
	Subsystem.InvalidateGeometry(FCustomNavTileTestEnv::MakeRegionBounds(Center));
	TestTrue(TEXT("Previous mesh remains available while the replacement is pending"),
		Subsystem.GetPublishedRegion(Key, true) == First);
	Env.BuildUntilIdle();

	const FCustomNavRegionStatus EmptyStatus = Subsystem.GetRegionStatus(Key);
	TestEqual(
		TEXT("The empty revision completed as NoGeometry"), EmptyStatus.LastOutcome, ECustomNavBuildStatus::NoGeometry);
	TestEqual(TEXT("No published revision remains"), EmptyStatus.PublishedRevision, uint64(0));
	TestFalse(TEXT("The retired mesh is no longer served as stale"), EmptyStatus.bPublishedIsStale);
	TestNull(
		TEXT("The debug consumer cannot retrieve the retired mesh"), Subsystem.GetPublishedRegion(Key, true).Get());
	const FCustomNavPathRequest Route =
		FCustomNavPathTestEnv::MakePathRequest(Key, FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(0, 0)),
			FCustomNavTileTestEnv::GetTileCenter(Center, FIntPoint(1, 0)));
	TestEqual(TEXT("Path queries have no mesh after the empty publication"), Subsystem.FindPath(Route).Status,
		ECustomNavPathStatus::MeshUnavailable);
	TestTrue(TEXT("The completed empty batch cleared the dirty tiles"), EmptyStatus.DirtyTiles.IsEmpty());
	TestTrue(TEXT("Existing readers can still hold their immutable snapshot"), First->NumPolygons() > 0);

	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	Subsystem.InvalidateGeometry(FCustomNavTileTestEnv::MakeRegionBounds(Center));
	Env.BuildUntilIdle();
	const FCustomNavRegionMeshPtr Restored = Subsystem.GetPublishedRegion(Key);
	TestTrue(TEXT("Adding walkable geometry publishes a new mesh"),
		Restored.IsValid() && Restored->Revision > First->Revision);
	return true;
}

#endif
