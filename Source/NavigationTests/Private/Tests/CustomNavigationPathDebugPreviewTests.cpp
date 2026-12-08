// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationPathTestEnv.h"
#include "Navigation/CustomNavigationPathResult.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Navigation/Debug/CustomNavigationDebugActor.h"
#include "Navigation/Debug/CustomNavigationDebugComponent.h"
#include "Navigation/Debug/CustomNavigationDebugPath.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// The debug actor previews its default route, draws failures, follows rebuilds and stays off after ClearPathPreview
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPathDebugPreviewTest, "CustomNavigation.Path.DebugPreview", FCustomNavPathTestEnv::Flags)

bool FCustomNavPathDebugPreviewTest::RunTest(const FString& Parameters)
{
	/** Floor half size of the scene the actor registers by default: 90% of its 2200 cm build volume. */
	constexpr double ActorSceneHalfSize = 1980.0;
	/** Lifts the goal above everything in the region, out of reach of the default projection extent [cm]. */
	constexpr double GoalLift = 1000.0;
	/** Start, at least one turn around the block, goal. */
	constexpr int32 MinDetourWaypoints = 3;
	/** The scene floor is at the actor's height. */
	constexpr double FloorZ = 0.0;
	FCustomNavPathTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	ACustomNavigationDebugActor* Actor = Env.SpawnDebugActor();
	if (Actor == nullptr)
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const UCustomNavigationDebugComponent& DebugDraw = *Actor->GetDebugDrawComponent();
	const FCustomNavRegionKey Key = Actor->GetRegionKey();
	// The endpoints are relative to the actor, which stands at the origin; the route is expected on the floor.
	const FCustomNavPathRequest FloorRequest = FCustomNavPathTestEnv::MakePathRequest(
		Key, FVector(FVector2D(Actor->PathStart), FloorZ), FVector(FVector2D(Actor->PathGoal), FloorZ));
	const FBox Blocker = FCustomNavPathTestEnv::GetDefaultSceneBlocker(FVector::ZeroVector, ActorSceneHalfSize);

	// Before the first build there is no mesh: only the endpoint markers are drawn.
	Actor->PreviewPath();
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Before the build"), Actor->GetLastPathResult(), ECustomNavPathStatus::MeshUnavailable);
	TestEqual(TEXT("Before the build: status property"), Actor->LastPathStatus, ECustomNavPathStatus::MeshUnavailable);
	TestTrue(TEXT("Before the build: endpoints drawn"), DebugDraw.GetPath().IsSet());

	// The preview stays on: the published region is searched without another PreviewPath call.
	Env.BuildDebugActor(*Actor);
	const FCustomNavPathResult First = Actor->GetLastPathResult();
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("After the build"), First, FloorRequest);
	TestEqual(TEXT("After the build: status property"), Actor->LastPathStatus, ECustomNavPathStatus::Complete);
	TestEqual(
		TEXT("After the build: published revision"), First.Revision, Subsystem.GetRegionStatus(Key).PublishedRevision);
	TestTrue(TEXT("After the build: route turns around the block"), First.Waypoints.Num() >= MinDetourWaypoints);
	TestFalse(TEXT("After the build: route goes around the block"),
		FCustomNavPathTestChecks::DoesRouteCross(First.Waypoints, Blocker));
	TestFalse(TEXT("After the build: summary"), Actor->LastPathSummary.IsEmpty());
	TestTrue(TEXT("After the build: mesh drawn"), DebugDraw.GetMesh().IsValid());
	if (TestTrue(TEXT("After the build: route drawn"), DebugDraw.GetPath().IsSet()))
	{
		TestTrue(TEXT("After the build: drawn waypoints"), DebugDraw.GetPath()->Waypoints == First.Waypoints);
	}

	Subsystem.InvalidateGeometry(Blocker.ShiftBy(FVector(100000.0, 0.0, 0.0)));
	TestEqual(
		TEXT("Unrelated invalidation preserves the preview"), Actor->GetLastPathResult().Revision, First.Revision);
	Subsystem.InvalidateGeometry(Blocker);
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Pending replacement"), Actor->GetLastPathResult(), ECustomNavPathStatus::MeshUnavailable);
	TestEqual(
		TEXT("Pending replacement: status property"), Actor->LastPathStatus, ECustomNavPathStatus::MeshUnavailable);
	TestTrue(
		TEXT("Pending replacement: summary"), Actor->LastPathSummary.Contains(TEXT("MeshUnavailable | revision 0")));
	if (TestTrue(TEXT("Pending replacement: endpoints drawn"), DebugDraw.GetPath().IsSet()))
	{
		TestEqual(TEXT("Pending replacement: no drawn route"), DebugDraw.GetPath()->Waypoints.Num(), 0);
	}
	Env.BuildUntilIdle();
	const FCustomNavPathResult AfterInvalidation = Actor->GetLastPathResult();
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Replacement preview"), AfterInvalidation, FloorRequest);
	TestTrue(TEXT("Replacement preview: newer revision"), AfterInvalidation.Revision > First.Revision);

	const FVector WorldOffset(10000.0, 0.0, 0.0);
	Actor->ApplyWorldOffset(WorldOffset, true);
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Actor rebased before the subsystem"), Actor->GetLastPathResult(), ECustomNavPathStatus::MeshUnavailable);
	Subsystem.ApplyWorldOriginShift(WorldOffset);
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("After world origin shift"), Actor->GetLastPathResult(), ECustomNavPathStatus::MeshUnavailable);
	if (TestTrue(TEXT("Origin shift: endpoints drawn"), DebugDraw.GetPath().IsSet()))
	{
		TestEqual(TEXT("Origin shift: no drawn route"), DebugDraw.GetPath()->Waypoints.Num(), 0);
		TestEqual(
			TEXT("Origin shift: start moved"), DebugDraw.GetPath()->RequestedStart, Actor->PathStart + WorldOffset);
	}
	Env.BuildUntilIdle();
	FCustomNavPathRequest ShiftedRequest = FloorRequest;
	ShiftedRequest.Start += WorldOffset;
	ShiftedRequest.Goal += WorldOffset;
	FCustomNavPathTestChecks::TestCompleteRoute(
		*this, TEXT("Preview in the new frame"), Actor->GetLastPathResult(), ShiftedRequest);

	// A goal out of reach of the navmesh fails, and the failure replaces the drawn route.
	const FVector Goal = Actor->PathGoal;
	Actor->PathGoal.Z += GoalLift;
	Actor->PreviewPath();
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Lifted goal"), Actor->GetLastPathResult(), ECustomNavPathStatus::GoalOffMesh);
	if (TestTrue(TEXT("Lifted goal: endpoints drawn"), DebugDraw.GetPath().IsSet()))
	{
		TestEqual(TEXT("Lifted goal: no drawn route"), DebugDraw.GetPath()->Waypoints.Num(), 0);
	}
	Actor->PathGoal = Goal;

	// A rebuild with other settings publishes a new revision, and the preview follows it.
	Actor->Settings.bBuildDetailMesh = false;
	Env.BuildDebugActor(*Actor);
	const FCustomNavPathResult Rebuilt = Actor->GetLastPathResult();
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("After the rebuild"), Rebuilt, ShiftedRequest);
	TestTrue(TEXT("After the rebuild: newer revision"), Rebuilt.Revision > First.Revision);
	TestEqual(TEXT("After the rebuild: published revision"), Rebuilt.Revision,
		Subsystem.GetRegionStatus(Key).PublishedRevision);

	// After ClearPathPreview the preview stays off, also across rebuilds.
	Actor->ClearPathPreview();
	Actor->Settings.bBuildDetailMesh = true;
	Env.BuildDebugActor(*Actor);
	TestTrue(TEXT("Cleared: the rebuild was published"),
		Subsystem.GetRegionStatus(Key).PublishedRevision > Rebuilt.Revision);
	TestEqual(TEXT("Cleared: status"), Actor->GetLastPathResult().Status, ECustomNavPathStatus::None);
	TestEqual(TEXT("Cleared: status property"), Actor->LastPathStatus, ECustomNavPathStatus::None);
	TestTrue(TEXT("Cleared: no summary"), Actor->LastPathSummary.IsEmpty());
	TestFalse(TEXT("Cleared: nothing drawn"), DebugDraw.GetPath().IsSet());
	Actor->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPathDebugPreviewRebaseTest, "CustomNavigation.Path.DebugPreviewRebase", FCustomNavPathTestEnv::Flags)

bool FCustomNavPathDebugPreviewRebaseTest::RunTest(const FString& Parameters)
{
	FCustomNavPathTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	ACustomNavigationDebugActor* Actor = Env.SpawnDebugActor();
	if (Actor == nullptr)
	{
		return false;
	}
	const UCustomNavigationDebugComponent& DebugDraw = *Actor->GetDebugDrawComponent();
	Actor->PreviewPath();

	const FVector Offset(10000.0, 0.0, 0.0);
	Actor->ApplyWorldOffset(Offset, true);
	Env.GetSubsystem().ApplyWorldOriginShift(Offset);
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Rebase before publication"), Actor->GetLastPathResult(),
		ECustomNavPathStatus::MeshUnavailable);
	if (TestTrue(TEXT("Rebase before publication: endpoint markers"), DebugDraw.GetPath().IsSet()))
	{
		TestEqual(TEXT("Rebase before publication: start moved"),
			DebugDraw.GetPath()->RequestedStart, Actor->GetActorTransform().TransformPosition(Actor->PathStart));
		TestEqual(TEXT("Rebase before publication: goal moved"),
			DebugDraw.GetPath()->RequestedGoal, Actor->GetActorTransform().TransformPosition(Actor->PathGoal));
		TestTrue(TEXT("Rebase before publication: no drawn route"), DebugDraw.GetPath()->Waypoints.IsEmpty());
	}

	AActor* Parent = Env.GetWorld()->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Attachment parent spawns"), Parent))
	{
		return false;
	}
	USceneComponent* ParentRoot = NewObject<USceneComponent>(Parent);
	Parent->SetRootComponent(ParentRoot);
	ParentRoot->RegisterComponent();
	if (!TestTrue(TEXT("Preview actor attaches"), Actor->AttachToActor(Parent, FAttachmentTransformRules::KeepWorldTransform)))
	{
		return false;
	}
	const FVector BeforeParentShift = Actor->GetActorLocation();
	Actor->ApplyWorldOffset(Offset, true);
	TestEqual(TEXT("Attached actor waits for parent movement"), Actor->GetActorLocation(), BeforeParentShift);
	Parent->ApplyWorldOffset(Offset, true);
	Env.GetSubsystem().ApplyWorldOriginShift(Offset);
	if (TestTrue(TEXT("Attached preview still draws markers"), DebugDraw.GetPath().IsSet()))
	{
		TestEqual(TEXT("Attached preview: start moved"),
			DebugDraw.GetPath()->RequestedStart, Actor->GetActorTransform().TransformPosition(Actor->PathStart));
		TestEqual(TEXT("Attached preview: goal moved"),
			DebugDraw.GetPath()->RequestedGoal, Actor->GetActorTransform().TransformPosition(Actor->PathGoal));
	}
	Actor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Parent->Destroy();

	Actor->PathProjectionExtent = FVector::ZeroVector;
	Actor->PreviewPath();
	Actor->ApplyWorldOffset(Offset, true);
	Env.GetSubsystem().ApplyWorldOriginShift(Offset);
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Rebase preserves invalid input"), Actor->GetLastPathResult(),
		ECustomNavPathStatus::InvalidInput);

	Actor->ClearPathPreview();
	Actor->ApplyWorldOffset(Offset, true);
	Env.GetSubsystem().ApplyWorldOriginShift(Offset);
	TestEqual(TEXT("Cleared preview remains off across rebase"), Actor->LastPathStatus, ECustomNavPathStatus::None);
	TestFalse(TEXT("Cleared preview still has no markers"), DebugDraw.GetPath().IsSet());
	Actor->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavDebugPathInvalidPositionsTest, "CustomNavigation.Path.DebugInvalidPositions",
	FCustomNavPathTestEnv::Flags)

bool FCustomNavDebugPathInvalidPositionsTest::RunTest(const FString& Parameters)
{
	UCustomNavigationDebugComponent* DebugDraw = NewObject<UCustomNavigationDebugComponent>();
	FCustomNavDebugPath Valid;
	Valid.RequestedGoal = FVector(100.0, 0.0, 0.0);
	Valid.Waypoints = {Valid.RequestedStart, Valid.RequestedGoal};
	DebugDraw->SetPath(Valid);
	TestTrue(TEXT("Valid route is retained"), DebugDraw->GetPath().IsSet());

	FCustomNavDebugPath Invalid = Valid;
	Invalid.RequestedStart.X = std::numeric_limits<double>::quiet_NaN();
	DebugDraw->SetPath(Invalid);
	TestFalse(TEXT("Non-finite start clears the route"), DebugDraw->GetPath().IsSet());

	DebugDraw->SetPath(Valid);
	Invalid = Valid;
	Invalid.RequestedGoal.Y = std::numeric_limits<double>::infinity();
	DebugDraw->SetPath(Invalid);
	TestFalse(TEXT("Non-finite goal clears the route"), DebugDraw->GetPath().IsSet());

	DebugDraw->SetPath(Valid);
	Invalid = Valid;
	Invalid.Waypoints.Last().Z = -std::numeric_limits<double>::infinity();
	DebugDraw->SetPath(Invalid);
	TestFalse(TEXT("Non-finite waypoint clears the route"), DebugDraw->GetPath().IsSet());

	DebugDraw->SetPath(Valid);
	TestTrue(TEXT("Valid route is accepted again"), DebugDraw->GetPath().IsSet());
	return true;
}

#endif
