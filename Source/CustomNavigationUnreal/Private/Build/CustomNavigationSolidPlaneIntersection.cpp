// Created for CustomNavigationUnreal

#include "Build/CustomNavigationSolidPlaneIntersection.h"
#include "Data/Struct/CustomNavigationCancellation.h"
#include "Data/Struct/CustomNavigationSolidVolume.h"

bool FCustomNavSolidPlaneIntersection::IsFeasible(
	const FCustomNavSolidVolume& Volume, const double Winding, const FCustomNavCancellation* Cancellation)
{
	if (Volume.Planes.IsEmpty())
	{
		return true;
	}

	const FVector Origin(Volume.Footprint[0].X, Volume.Footprint[0].Y, Volume.MinZ);
	const double Height = Volume.MaxZ - Volume.MinZ;
	double Extent = Height;
	TArray<FPlane> Constraints;
	Constraints.Add(FPlane(FVector::DownVector, 0.0));
	Constraints.Add(FPlane(FVector::UpVector, Height));
	for (int32 Index = 0; Index < Volume.Footprint.Num(); ++Index)
	{
		if (IsCancelled(Cancellation))
		{
			return false;
		}
		const FVector2D& A = Volume.Footprint[Index];
		const FVector2D& B = Volume.Footprint[(Index + 1) % Volume.Footprint.Num()];
		const FVector2D Edge = (B - A).GetSafeNormal(0.0);
		const FVector Normal(Winding * Edge.Y, -Winding * Edge.X, 0.0);
		const FVector Local(A.X - Origin.X, A.Y - Origin.Y, 0.0);
		Constraints.Add(FPlane(Normal, FVector::DotProduct(Normal, Local)));
		Extent = FMath::Max3(Extent, FMath::Abs(Local.X), FMath::Abs(Local.Y));
	}

	// Every point in the prism lies within this radius of the local origin in any projected direction.
	const double Radius = 2.0 * Extent + PlaneTolerance;
	if (!FMath::IsFinite(Radius))
	{
		return false;
	}

	FVector Candidate = FVector::ZeroVector;
	for (const FPlane& WorldPlane : Volume.Planes)
	{
		if (IsCancelled(Cancellation))
		{
			return false;
		}
		const double NormalLength = WorldPlane.GetNormal().Size();
		const FPlane LocalPlane(WorldPlane.GetNormal() / NormalLength, -WorldPlane.PlaneDot(Origin) / NormalLength);
		if (!FMath::IsFinite(LocalPlane.W))
		{
			return false;
		}
		// If a new half-space excludes the previous point, any remaining intersection crosses its boundary:
		// the segment from the previous point to a feasible point stays inside every earlier half-space.
		if (LocalPlane.PlaneDot(Candidate) > PlaneTolerance
			&& !FindFeasiblePointOnPlane(LocalPlane, Constraints, Radius, Cancellation, Candidate))
		{
			return false;
		}
		Constraints.Add(LocalPlane);
	}
	return true;
}

bool FCustomNavSolidPlaneIntersection::FindFeasiblePointOnPlane(const FPlane& Boundary,
	TConstArrayView<FPlane> PriorPlanes, const double Radius, const FCustomNavCancellation* Cancellation,
	FVector& OutPoint)
{
	const FVector Normal = Boundary.GetNormal();
	const FVector Center = Normal * (Boundary.W + PlaneTolerance);
	FVector U;
	FVector V;
	Normal.FindBestAxisVectors(U, V);
	U *= Radius;
	V *= Radius;
	TArray<FVector> Polygon = {Center - U - V, Center + U - V, Center + U + V, Center - U + V};
	TArray<FVector> Scratch;
	for (const FPlane& Plane : PriorPlanes)
	{
		if (IsCancelled(Cancellation))
		{
			return false;
		}
		ClipPolygon(Plane, Polygon, Scratch);
		if (Scratch.IsEmpty())
		{
			return false;
		}
		Swap(Polygon, Scratch);
	}
	OutPoint = Polygon[0];
	return !OutPoint.ContainsNaN();
}

void FCustomNavSolidPlaneIntersection::ClipPolygon(
	const FPlane& Plane, TConstArrayView<FVector> Input, TArray<FVector>& Output)
{
	Output.Reset();
	FVector Previous = Input.Last();
	double PreviousDistance = Plane.PlaneDot(Previous) - PlaneTolerance;
	for (const FVector& Point : Input)
	{
		const double Distance = Plane.PlaneDot(Point) - PlaneTolerance;
		const bool bIsInside = Distance <= 0.0;
		if (bIsInside != (PreviousDistance <= 0.0))
		{
			Output.Add(FMath::Lerp(Previous, Point, PreviousDistance / (PreviousDistance - Distance)));
		}
		if (bIsInside)
		{
			Output.Add(Point);
		}
		Previous = Point;
		PreviousDistance = Distance;
	}
}

bool FCustomNavSolidPlaneIntersection::IsCancelled(const FCustomNavCancellation* Cancellation)
{
	return Cancellation != nullptr && Cancellation->IsCancelled();
}
