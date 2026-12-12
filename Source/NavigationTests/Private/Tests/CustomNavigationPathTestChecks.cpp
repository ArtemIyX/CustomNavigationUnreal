// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Data/Struct/CustomNavigationPathRequest.h"
#include "Data/Struct/CustomNavigationPathResult.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

bool FCustomNavPathTestChecks::DoesRouteCross(const TArray<FVector>& Waypoints, const FBox& Box)
{
	for (int32 Index = 1; Index < Waypoints.Num(); ++Index)
	{
		const FVector& SegmentStart = Waypoints[Index - 1];
		const FVector& SegmentEnd = Waypoints[Index];
		if (FMath::LineBoxIntersection(Box, SegmentStart, SegmentEnd, SegmentEnd - SegmentStart))
		{
			return true;
		}
	}
	return false;
}

bool FCustomNavPathTestChecks::IsNearXY(const FVector& Actual, const FVector& Expected)
{
	return FVector2D(Actual).Equals(FVector2D(Expected), EndpointToleranceXY);
}

double FCustomNavPathTestChecks::ComputeLength(const TArray<FVector>& Waypoints)
{
	double Length = 0.0;
	for (int32 Index = 1; Index < Waypoints.Num(); ++Index)
	{
		Length += FVector::Dist(Waypoints[Index - 1], Waypoints[Index]);
	}
	return Length;
}

void FCustomNavPathTestChecks::TestFailure(
	FAutomationTestBase& Test, const FString& What, const FCustomNavPathResult& Result, ECustomNavPathStatus Expected)
{
	const FString StatusName =
		StaticEnum<ECustomNavPathStatus>()->GetNameStringByValue(static_cast<int64>(Result.Status));
	Test.TestEqual(*FString::Printf(TEXT("%s: status (got %s)"), *What, *StatusName), Result.Status, Expected);
	Test.TestFalse(*FString::Printf(TEXT("%s: no route"), *What), Result.HasRoute());
	Test.TestEqual(*FString::Printf(TEXT("%s: no waypoints"), *What), Result.Waypoints.Num(), 0);
	const bool bHasQueriedMesh =
		Expected != ECustomNavPathStatus::InvalidInput && Expected != ECustomNavPathStatus::MeshUnavailable;
	Test.TestEqual(*FString::Printf(TEXT("%s: revision reported only for a queried mesh"), *What), Result.Revision > 0,
		bHasQueriedMesh);
}

void FCustomNavPathTestChecks::TestCompleteRoute(FAutomationTestBase& Test, const FString& What,
	const FCustomNavPathResult& Result, const FCustomNavPathRequest& Request)
{
	const FString StatusName =
		StaticEnum<ECustomNavPathStatus>()->GetNameStringByValue(static_cast<int64>(Result.Status));
	Test.TestEqual(*FString::Printf(TEXT("%s: status (got %s)"), *What, *StatusName), Result.Status,
		ECustomNavPathStatus::Complete);
	Test.TestTrue(*FString::Printf(TEXT("%s: revision reported"), *What), Result.Revision > 0);
	if (!Test.TestTrue(*FString::Printf(TEXT("%s: at least start and goal"), *What), Result.Waypoints.Num() >= 2))
	{
		return;
	}
	const FVector& First = Result.Waypoints[0];
	const FVector& Last = Result.Waypoints.Last();
	Test.TestTrue(
		*FString::Printf(TEXT("%s: starts at %s (got %s)"), *What, *Request.Start.ToString(), *First.ToString()),
		IsNearXY(First, Request.Start));
	Test.TestTrue(*FString::Printf(TEXT("%s: ends at %s (got %s)"), *What, *Request.Goal.ToString(), *Last.ToString()),
		IsNearXY(Last, Request.Goal));
	Test.TestTrue(*FString::Printf(TEXT("%s: start on the surface"), *What),
		FMath::Abs(First.Z - Request.Start.Z) <= SurfaceToleranceZ);
	Test.TestTrue(*FString::Printf(TEXT("%s: goal on the surface"), *What),
		FMath::Abs(Last.Z - Request.Goal.Z) <= SurfaceToleranceZ);
}

#endif
