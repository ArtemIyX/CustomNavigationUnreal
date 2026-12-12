// Created by Stalker7274

#include "Tests/CustomNavigationTileBuildListener.h"
#include "Tests/CustomNavigationTileBuildTimes.h"
#include "Tests/CustomNavigationTileChurnReport.h"
#include "Tests/CustomNavigationTileChurnSimulation.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileObservedChurnTest, "CustomNavigation.Tiles.ObservedChurn", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileObservedChurnTest::RunTest(const FString& Parameters)
{
	FCustomNavTileTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("ObservedChurn"), TEXT("Default"));
	constexpr double BoxHalfWidth = 100.0;
	constexpr double BoxHalfHeight = FCustomNavTileTestEnv::ObstacleHeight / 2.0;
	constexpr double MoveOffset = 80.0;
	const FVector Positions[] = {FVector(-MoveOffset, 0.0, BoxHalfHeight), FVector(MoveOffset, 0.0, BoxHalfHeight)};

	AActor* Owner = Env.GetWorld()->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Blocker actor"), Owner))
	{
		return false;
	}
	UBoxComponent* Box = NewObject<UBoxComponent>(Owner);
	Owner->SetRootComponent(Box);
	Box->SetMobility(EComponentMobility::Movable);
	Box->SetBoxExtent(FVector(BoxHalfWidth, BoxHalfWidth, BoxHalfHeight));
	Box->SetWorldLocation(Positions[0]);
	Box->RegisterComponent();

	const TSharedRef<FCustomNavBoxGeometryProvider> Provider = MakeShared<FCustomNavBoxGeometryProvider>();
	Provider->SetReportsGeometryChanges(true);
	if (!TestTrue(TEXT("Registered blocker"), Provider->RegisterBox(Box)))
	{
		return false;
	}
	TArray<FBox> Changes;
	Provider->GatherChanges(Changes);
	Subsystem.RegisterGeometryProvider(Provider);
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);

	const FCustomNavRegionKey ReferenceKey(TEXT("ObservedChurnReference"), TEXT("Default"));
	TArray<FCustomNavRegionMeshPtr> References;
	for (const FVector& Position : Positions)
	{
		Box->SetWorldLocation(Position);
		Changes.Reset();
		Provider->GatherChanges(Changes);
		const FCustomNavRegionMeshPtr Reference = Env.BuildRegion(ReferenceKey, Center);
		if (!Reference.IsValid())
		{
			return false;
		}
		References.Add(Reference);
		Subsystem.RemoveRegion(ReferenceKey);
	}
	const bool bDistinctReferences = References[0]->PolyVertices != References[1]->PolyVertices;
	if (!TestTrue(TEXT("The two blocker positions produce distinguishable meshes"), bDistinctReferences))
	{
		return false;
	}

	FCustomNavTileChurnSimulation Simulation(Env, Key);
	if (!TestTrue(TEXT("Tiled region requested"), Env.RequestRegion(Key, Center) != 0))
	{
		return false;
	}

	constexpr int32 NumFrames = 180;
	// Sample both positions when there is no tile collection between polls.
	constexpr int32 PollFrames = 13;
	constexpr int32 ExpectedPublications = 2;
	constexpr double QuietSeconds = 2.0;
	FCustomNavRegionMeshPtr Latest;
	int32 NumPublished = 0;
	for (int32 Frame = 0; Frame < NumFrames; ++Frame)
	{
		Simulation.BeginFrame();
		if (Frame % PollFrames == 0)
		{
			Changes.Reset();
			Provider->GatherChanges(Changes);
			for (const FBox& Bounds : Changes)
			{
				Subsystem.InvalidateGeometry(Bounds);
			}
		}
		// Moving after the poll leaves collection as the first observer of this change.
		Box->SetWorldLocation(Positions[Frame % UE_ARRAY_COUNT(Positions)]);
		Simulation.EndFrame();
		const FCustomNavRegionMeshPtr Mesh = Subsystem.GetPublishedRegion(Key, true);
		if (!Mesh.IsValid() || Mesh == Latest)
		{
			continue;
		}
		Latest = Mesh;
		++NumPublished;
		bool bMatchesReference = false;
		for (const FCustomNavRegionMeshPtr& Reference : References)
		{
			const bool bSamePolygons =
				Mesh->PolyVertices == Reference->PolyVertices && Mesh->PolyIndices == Reference->PolyIndices;
			bMatchesReference |= bSamePolygons && Mesh->DetailVertices == Reference->DetailVertices;
		}
		TestTrue(TEXT("Each publication matches a complete rebuild at one blocker position"), bMatchesReference);
	}

	TestTrue(
		TEXT("The first and later batches publish while the blocker is moving"), NumPublished >= ExpectedPublications);
	Simulation.RunQuiet(QuietSeconds);
	TestTrue(TEXT("A current mesh publishes once motion stops"), Subsystem.GetPublishedRegion(Key).IsValid());
	return true;
}

#endif
