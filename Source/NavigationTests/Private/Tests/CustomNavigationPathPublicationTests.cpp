// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationPathTestEnv.h"
#include "Navigation/CustomNavigationHardcodedProvider.h"
#include "Navigation/CustomNavigationPathResult.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Misc/AutomationTest.h"
#include "Misc/CoreDelegates.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Only the current published mesh is searched: never one that is pending replacement, obsolete or in an old origin
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPathPublicationTest, "CustomNavigation.Path.Publication", FCustomNavPathTestEnv::Flags)

bool FCustomNavPathPublicationTest::RunTest(const FString& Parameters)
{
	constexpr double FloorHalfSize = 800.0;
	constexpr double EndpointOffset = 600.0;
	/** A wall across the direct line between the endpoints, shorter than the floor so the route goes around it. */
	constexpr double WallHalfThickness = 50.0;
	constexpr double WallHalfLength = 400.0;
	constexpr double WallHeight = 300.0;
	constexpr int32 OriginShiftX = 500;
	FCustomNavPathTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionKey Key(TEXT("Published"), TEXT("Default"));
	Env.GetProvider().AddPlane(Center, FVector2D(FloorHalfSize));
	if (!Env.BuildRegion(Key, Center, FCustomNavBuildSettings()))
	{
		return false;
	}
	const FCustomNavPathRequest Request = FCustomNavPathTestEnv::MakePathRequest(
		Key, Center - FVector(EndpointOffset, 0.0, 0.0), Center + FVector(EndpointOffset, 0.0, 0.0));
	const FCustomNavPathResult First = Subsystem.FindPath(Request);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("First build"), First, Request);

	// The geometry changed: the old mesh is still held as stale, but a query must not search it.
	const FBox Wall(Center - FVector(WallHalfThickness, WallHalfLength, 0.0),
		Center + FVector(WallHalfThickness, WallHalfLength, WallHeight));
	// Also below the floor, so a segment at floor height through the wall is caught.
	const FBox WallCheck = Wall.ExpandBy(FVector(0.0, 0.0, WallHeight));
	Env.GetProvider().AddBox(Wall);
	Subsystem.InvalidateGeometry(Wall);
	TestTrue(TEXT("Pending: the old mesh is still held"), Subsystem.GetPublishedRegion(Key, true).IsValid());
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Pending replacement"), Subsystem.FindPath(Request), ECustomNavPathStatus::MeshUnavailable);
	Subsystem.FlushPendingBuilds();
	TestTrue(TEXT("Replacement build launched"), Subsystem.IsBuildRunning());
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Replacement building"), Subsystem.FindPath(Request), ECustomNavPathStatus::MeshUnavailable);

	// Another change while the replacement builds makes its result obsolete: it is dropped, never searched.
	Subsystem.InvalidateGeometry(Wall);
	const int32 DiscardedBefore = Subsystem.GetRegionStatus(Key).DiscardedCompletions;
	Env.RunJobs();
	TestEqual(
		TEXT("Obsolete result discarded"), Subsystem.GetRegionStatus(Key).DiscardedCompletions, DiscardedBefore + 1);
	TestEqual(TEXT("Obsolete result not published"), Subsystem.GetRegionStatus(Key).PublishedRevision, First.Revision);
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("After the obsolete result"), Subsystem.FindPath(Request), ECustomNavPathStatus::MeshUnavailable);

	// The replacement is searched as soon as it is published.
	Env.BuildUntilIdle();
	const FCustomNavPathResult Replaced = Subsystem.FindPath(Request);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Replacement"), Replaced, Request);
	TestTrue(TEXT("Replacement: newer revision"), Replaced.Revision > First.Revision);
	TestEqual(
		TEXT("Replacement: published revision"), Replaced.Revision, Subsystem.GetRegionStatus(Key).PublishedRevision);
	TestFalse(TEXT("Replacement: route goes around the wall"),
		FCustomNavPathTestChecks::DoesRouteCross(Replaced.Waypoints, WallCheck));

	// Moving the world origin by +X moves every position by -X. The mesh in the old frame is never searched again.
	UWorld* World = Env.GetWorld();
	const FIntVector FirstOrigin(OriginShiftX, 0, 0);
	const FIntVector SecondOrigin = FirstOrigin * 2;
	FCoreDelegates::PostWorldOriginOffset.Broadcast(World, FIntVector::ZeroValue, FirstOrigin);
	TestFalse(TEXT("Origin shift: old-frame mesh dropped"), Subsystem.GetPublishedRegion(Key, true).IsValid());
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Origin shift: old frame"), Subsystem.FindPath(Request), ECustomNavPathStatus::MeshUnavailable);

	// A result built before a second shift is in the previous frame and is discarded.
	Subsystem.FlushPendingBuilds();
	const int32 DiscardedBeforeShift = Subsystem.GetRegionStatus(Key).DiscardedCompletions;
	FCoreDelegates::PostWorldOriginOffset.Broadcast(World, FirstOrigin, SecondOrigin);
	Env.RunJobs();
	TestEqual(TEXT("Origin shift: previous-frame result discarded"),
		Subsystem.GetRegionStatus(Key).DiscardedCompletions, DiscardedBeforeShift + 1);
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Origin shift: previous frame"), Subsystem.FindPath(Request),
		ECustomNavPathStatus::MeshUnavailable);

	// The rebuild in the new frame finds the same route, moved with the world.
	Env.BuildUntilIdle();
	const FVector Shift = -FVector(SecondOrigin);
	const FCustomNavPathRequest Shifted =
		FCustomNavPathTestEnv::MakePathRequest(Key, Request.Start + Shift, Request.Goal + Shift);
	const FCustomNavPathResult Moved = Subsystem.FindPath(Shifted);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Origin shift: new frame"), Moved, Shifted);
	TestFalse(TEXT("Origin shift: route goes around the moved wall"),
		FCustomNavPathTestChecks::DoesRouteCross(Moved.Waypoints, WallCheck.ShiftBy(Shift)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavProviderInvalidationReentryTest,
	"CustomNavigation.Path.ProviderInvalidationReentry", FCustomNavPathTestEnv::Flags)

bool FCustomNavProviderInvalidationReentryTest::RunTest(const FString& Parameters)
{
	FCustomNavPathTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const TSharedRef<FCustomNavHardcodedGeometryProvider> Provider = MakeShared<FCustomNavHardcodedGeometryProvider>();
	const FCustomNavGeometryProviderHandle Earlier = Subsystem.RegisterGeometryProvider(Provider);
	const FCustomNavRegionKey Key(TEXT("ProviderInvalidation"), TEXT("Default"));
	const FVector Center = FVector::ZeroVector;
	Env.AddDefaultScene(Center);
	if (!Env.BuildRegion(Key, Center, FCustomNavBuildSettings()))
	{
		return false;
	}

	class FProviderSwap
	{
	public:
		void OnInvalidated(const FCustomNavRegionKey&)
		{
			Subsystem.UnregisterGeometryProvider(Earlier);
			Replacement = Subsystem.RegisterGeometryProvider(Provider);
		}

		UCustomNavigationWorldSubsystem& Subsystem;
		const TSharedRef<FCustomNavHardcodedGeometryProvider>& Provider;
		FCustomNavGeometryProviderHandle Earlier;
		FCustomNavGeometryProviderHandle Replacement;
	};

	FProviderSwap Swap{Subsystem, Provider, Earlier, {}};
	const int32 OriginalCount = Subsystem.NumGeometryProviders();
	const FDelegateHandle Subscription = Subsystem.OnRegionMeshInvalidated.AddRaw(&Swap, &FProviderSwap::OnInvalidated);
	const FCustomNavGeometryProviderHandle Outer = Subsystem.RegisterGeometryProvider(Provider);
	Subsystem.OnRegionMeshInvalidated.Remove(Subscription);

	TestTrue(TEXT("Invalidation callback registered a replacement"), Swap.Replacement.IsValid());
	TestEqual(TEXT("Outer registration keeps its assigned handle"), Outer.Id, Earlier.Id + 1);
	TestTrue(TEXT("Replacement gets a different handle"), !(Outer == Swap.Replacement));
	TestEqual(TEXT("Both new registrations are present"), Subsystem.NumGeometryProviders(), OriginalCount + 1);
	Subsystem.UnregisterGeometryProvider(Outer);
	TestEqual(TEXT("Outer registration can be removed"), Subsystem.NumGeometryProviders(), OriginalCount);
	Subsystem.UnregisterGeometryProvider(Swap.Replacement);
	TestEqual(TEXT("Replacement can be removed independently"), Subsystem.NumGeometryProviders(), OriginalCount - 1);
	return true;
}

#endif
