// Created by Stalker7274

#include "Navigation/Debug/CustomNavigationDebugComponent.h"
#include "DebugRenderSceneProxy.h"

void UCustomNavigationDebugComponent::SetPath(const FCustomNavDebugPath& InPath)
{
	if (InPath.RequestedStart.ContainsNaN() || InPath.RequestedGoal.ContainsNaN())
	{
		ClearPath();
		return;
	}
	for (const FVector& Point : InPath.Waypoints)
	{
		if (Point.ContainsNaN())
		{
			ClearPath();
			return;
		}
	}
	Path = InPath;
	RefreshDrawing();
}

void UCustomNavigationDebugComponent::ClearPath()
{
	if (!Path.IsSet())
	{
		return;
	}
	Path.Reset();
	RefreshDrawing();
}

void UCustomNavigationDebugComponent::AddPathToProxy(FDebugRenderSceneProxy& Proxy) const
{
	if (!Path.IsSet())
	{
		return;
	}
	const FCustomNavDebugPath& Route = Path.GetValue();
	Proxy.Stars.Emplace(Route.RequestedStart, Route.Color, PathMarkerSize);
	Proxy.Stars.Emplace(Route.RequestedGoal, Route.Color, PathMarkerSize);
	if (Route.Waypoints.IsEmpty())
	{
		return;
	}
	// Above the mesh fill and edges, so the route is never hidden by them.
	const FVector Lift = GetPathLift();
	Proxy.Lines.Reserve(Proxy.Lines.Num() + Route.Waypoints.Num());
	for (int32 PointIndex = 0; PointIndex + 1 < Route.Waypoints.Num(); ++PointIndex)
	{
		const FVector SegmentStart = Route.Waypoints[PointIndex] + Lift;
		const FVector SegmentEnd = Route.Waypoints[PointIndex + 1] + Lift;
		Proxy.Lines.Emplace(SegmentStart, SegmentEnd, Route.Color, PathThickness);
	}
	for (const FVector& Point : Route.Waypoints)
	{
		Proxy.Spheres.Emplace(PathWaypointRadius, Point + Lift, FLinearColor(Route.Color));
	}
	// Dashes show how far the endpoints were projected, and where a partial route stops short of the goal.
	Proxy.DashedLines.Emplace(Route.RequestedStart, Route.Waypoints[0] + Lift, Route.Color, PathDashSize);
	Proxy.DashedLines.Emplace(Route.RequestedGoal, Route.Waypoints.Last() + Lift, Route.Color, PathDashSize);
}

FVector UCustomNavigationDebugComponent::GetPathLift() const
{
	return FVector(0.0, 0.0, static_cast<double>(DrawOffsetZ) * PathLiftScale);
}

FBox UCustomNavigationDebugComponent::GetPathBounds() const
{
	if (!Path.IsSet())
	{
		return FBox(ForceInit);
	}
	const FCustomNavDebugPath& Route = Path.GetValue();
	const FVector MarkerExtent(PathMarkerSize);
	FBox PathBox = FBox::BuildAABB(Route.RequestedStart, MarkerExtent);
	PathBox += FBox::BuildAABB(Route.RequestedGoal, MarkerExtent);

	const FVector Lift = GetPathLift();
	const FVector WaypointExtent(PathWaypointRadius);
	for (const FVector& Point : Route.Waypoints)
	{
		PathBox += FBox::BuildAABB(Point + Lift, WaypointExtent);
	}
	return PathBox;
}
