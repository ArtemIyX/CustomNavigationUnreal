#include "Navigation/Debug/CustomNavigationDebugComponent.h"
#include "Navigation/Debug/CustomNavigationDebugPath.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavDebugPathBoundsTest, "CustomNavigation.Path.DebugPathBounds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCustomNavDebugPathBoundsTest::RunTest(const FString& Parameters)
{
	UCustomNavigationDebugComponent* DebugDraw = NewObject<UCustomNavigationDebugComponent>();
	FCustomNavDebugPath Path;
	Path.RequestedStart = FVector(100.0, 0.0, 50.0);
	Path.RequestedGoal = FVector(200.0, 0.0, 50.0);
	Path.Waypoints = {FVector(100.0, 10.0, 0.0), FVector(200.0, 20.0, 0.0)};
	constexpr float LargeDrawOffset = 1000.0f;
	constexpr double WaypointLiftScale = 3.0;
	constexpr double WaypointRadius = 10.0;
	constexpr double MarkerSize = 40.0;

	for (const float DrawOffset : {LargeDrawOffset, -LargeDrawOffset})
	{
		DebugDraw->DrawOffsetZ = DrawOffset;
		DebugDraw->SetPath(Path);
		const FBox Bounds = DebugDraw->Bounds.GetBox();
		const FVector Lift(0.0, 0.0, DrawOffset * WaypointLiftScale);
		for (const FVector& Waypoint : Path.Waypoints)
		{
			TestTrue(TEXT("Bounds enclose the lifted waypoint sphere"),
				Bounds.IsInsideOrOn(FBox::BuildAABB(Waypoint + Lift, FVector(WaypointRadius))));
		}
		TestTrue(TEXT("Bounds enclose the requested start marker"),
			Bounds.IsInsideOrOn(FBox::BuildAABB(Path.RequestedStart, FVector(MarkerSize))));
		TestTrue(TEXT("Bounds enclose the requested goal marker"),
			Bounds.IsInsideOrOn(FBox::BuildAABB(Path.RequestedGoal, FVector(MarkerSize))));
	}

	Path.Waypoints.Reset();
	DebugDraw->SetPath(Path);
	const FBox MarkerOnlyBounds = DebugDraw->Bounds.GetBox();
	TestTrue(TEXT("Marker-only preview retains bounds"), MarkerOnlyBounds.IsInsideOrOn(Path.RequestedGoal));
	TestFalse(TEXT("Marker-only preview has no lifted bounds"),
		MarkerOnlyBounds.IsInsideOrOn(Path.RequestedGoal + FVector(0.0, 0.0, -LargeDrawOffset * WaypointLiftScale)));

	DebugDraw->ClearPath();
	TestFalse(TEXT("Clearing the path removes the marker bounds"),
		DebugDraw->Bounds.GetBox().IsInsideOrOn(Path.RequestedGoal));
	return true;
}

#endif
