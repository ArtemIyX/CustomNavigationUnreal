// Created by Stalker7274

#include "Navigation/CustomNavigationPolygonClipper.h"

void FCustomNavPolygonClipper::ClipToAxis(
	const TArray<FVector>& In, const int32 Axis, const double Limit, const bool bKeepAbove, TArray<FVector>& Out)
{
	Out.Reset();
	const int32 Num = In.Num();
	for (int32 Index = 0; Index < Num; ++Index)
	{
		const FVector& A = In[Index];
		const FVector& B = In[(Index + 1) % Num];
		const double DistA = bKeepAbove ? A[Axis] - Limit : Limit - A[Axis];
		const double DistB = bKeepAbove ? B[Axis] - Limit : Limit - B[Axis];
		if (DistA >= 0.0)
		{
			Out.Add(A);
		}
		if ((DistA >= 0.0) != (DistB >= 0.0))
		{
			const double T = DistA / (DistA - DistB);
			FVector Cut = A + (B - A) * T;
			Cut[Axis] = Limit; // exact on the clip plane
			Out.Add(Cut);
		}
	}
}

void FCustomNavPolygonClipper::ClipToAxes(
	const TArray<FVector>& Polygon, const FBox& Box, const int32 NumAxes, TArray<FVector>& OutPolygon)
{
	TArray<FVector> Scratch;
	OutPolygon = Polygon;
	for (int32 Axis = 0; Axis < NumAxes; ++Axis)
	{
		ClipToAxis(OutPolygon, Axis, Box.Min[Axis], true, Scratch);
		ClipToAxis(Scratch, Axis, Box.Max[Axis], false, OutPolygon);
	}
}

void FCustomNavPolygonClipper::ClipToBox(const TArray<FVector>& Polygon, const FBox& Box, TArray<FVector>& OutPolygon)
{
	static constexpr int32 NumAxes = 3;
	ClipToAxes(Polygon, Box, NumAxes, OutPolygon);
}

void FCustomNavPolygonClipper::ClipToBoxXY(const TArray<FVector>& Polygon, const FBox& Box, TArray<FVector>& OutPolygon)
{
	static constexpr int32 NumHorizontalAxes = 2;
	ClipToAxes(Polygon, Box, NumHorizontalAxes, OutPolygon);
}
