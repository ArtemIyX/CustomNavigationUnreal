// Created by Stalker7274

#include "Geometry/CustomNavigationPolygonClipper.h"
#include "Data/Struct/CustomNavigationCancellation.h"

bool FCustomNavPolygonClipper::ClipToAxis(const TArray<FVector>& In, const int32 Axis, const double Limit,
	const bool bKeepAbove, TArray<FVector>& Out, const FCustomNavCancellation* Cancellation)
{
	Out.Reset();
	const int32 Num = In.Num();
	for (int32 Index = 0; Index < Num; ++Index)
	{
		if (Cancellation != nullptr && Cancellation->IsCancelled())
		{
			return false;
		}
		const int32 NextIndex = Index + 1 < Num ? Index + 1 : 0;
		const FVector& A = In[Index];
		const FVector& B = In[NextIndex];
		const double DistA = bKeepAbove ? A[Axis] - Limit : Limit - A[Axis];
		const double DistB = bKeepAbove ? B[Axis] - Limit : Limit - B[Axis];
		if (DistA >= 0.0)
		{
			Out.Add(A);
		}
		// Only a strict crossing is cut: an end on the plane is already kept as a vertex, and cutting there would add it twice.
		if ((DistA > 0.0 && DistB < 0.0) || (DistA < 0.0 && DistB > 0.0))
		{
			const double T = DistA / (DistA - DistB);
			FVector Cut = A + (B - A) * T;
			Cut[Axis] = Limit; // exact on the clip plane
			Out.Add(Cut);
		}
	}
	return true;
}

void FCustomNavPolygonClipper::ClipToAxes(const TArray<FVector>& Polygon, const FBox& Box, const int32 NumAxes,
	TArray<FVector>& OutPolygon, TArray<FVector>& Scratch, const FCustomNavCancellation* Cancellation)
{
	check(&Polygon != &OutPolygon && &Polygon != &Scratch && &OutPolygon != &Scratch);
	// The first step reads the input itself, so it is never copied.
	const TArray<FVector>* Source = &Polygon;
	for (int32 Axis = 0; Axis < NumAxes; ++Axis)
	{
		if (!ClipToAxis(*Source, Axis, Box.Min[Axis], true, Scratch, Cancellation)
			|| !ClipToAxis(Scratch, Axis, Box.Max[Axis], false, OutPolygon, Cancellation))
		{
			OutPolygon.Reset();
			return;
		}
		Source = &OutPolygon;
	}
}

void FCustomNavPolygonClipper::ClipToBox(
	const TArray<FVector>& Polygon, const FBox& Box, TArray<FVector>& OutPolygon, TArray<FVector>& Scratch)
{
	static constexpr int32 NumAxes = 3;
	ClipToAxes(Polygon, Box, NumAxes, OutPolygon, Scratch, nullptr);
}

void FCustomNavPolygonClipper::ClipToBoxXY(const TArray<FVector>& Polygon, const FBox& Box,
	TArray<FVector>& OutPolygon, TArray<FVector>& Scratch, const FCustomNavCancellation* Cancellation)
{
	static constexpr int32 NumHorizontalAxes = 2;
	ClipToAxes(Polygon, Box, NumHorizontalAxes, OutPolygon, Scratch, Cancellation);
}
