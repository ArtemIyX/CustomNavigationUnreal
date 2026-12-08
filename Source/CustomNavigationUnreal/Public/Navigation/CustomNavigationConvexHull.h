// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/** Convex hull of a point set in the XY plane. */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavConvexHull
{
public:
	/** Andrew's monotone chain: counter-clockwise, without collinear points. Sorts Points. */
	static void Compute(TArray<FVector2D>& Points, TArray<FVector2D>& OutHull);

private:
	static double Cross(const FVector2D& Origin, const FVector2D& A, const FVector2D& B);
	static bool IsLexicallyLess(const FVector2D& A, const FVector2D& B);
};
