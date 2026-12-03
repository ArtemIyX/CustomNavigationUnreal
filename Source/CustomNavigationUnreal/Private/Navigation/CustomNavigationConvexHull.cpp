// Created by Stalker7274

#include "Navigation/CustomNavigationConvexHull.h"

double FCustomNavConvexHull::Cross(const FVector2D& Origin, const FVector2D& A, const FVector2D& B)
{
	return (A.X - Origin.X) * (B.Y - Origin.Y) - (A.Y - Origin.Y) * (B.X - Origin.X);
}

bool FCustomNavConvexHull::IsLexicallyLess(const FVector2D& A, const FVector2D& B)
{
	return A.X < B.X || (A.X == B.X && A.Y < B.Y);
}

void FCustomNavConvexHull::Compute(TArray<FVector2D>& Points, TArray<FVector2D>& OutHull)
{
	Points.Sort(&FCustomNavConvexHull::IsLexicallyLess);
	const int32 Num = Points.Num();
	OutHull.Reset(Num + 1);
	// Lower chain left to right, then upper chain right to left; a non-left turn drops the middle point.
	for (int32 Index = 0; Index < Num; ++Index)
	{
		while (OutHull.Num() >= 2 && Cross(OutHull[OutHull.Num() - 2], OutHull.Last(), Points[Index]) <= 0.0)
		{
			OutHull.Pop(EAllowShrinking::No);
		}
		OutHull.Add(Points[Index]);
	}
	const int32 LowerNum = OutHull.Num() + 1;
	for (int32 Index = Num - 2; Index >= 0; --Index)
	{
		while (OutHull.Num() >= LowerNum && Cross(OutHull[OutHull.Num() - 2], OutHull.Last(), Points[Index]) <= 0.0)
		{
			OutHull.Pop(EAllowShrinking::No);
		}
		OutHull.Add(Points[Index]);
	}
	// The last point repeats the first one.
	if (OutHull.Num() > 1)
	{
		OutHull.Pop(EAllowShrinking::No);
	}
}
