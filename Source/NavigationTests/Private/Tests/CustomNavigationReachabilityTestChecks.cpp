// Created by Stalker7274

#include "Tests/CustomNavigationReachabilityTestChecks.h"
#include "Data/CustomNavigationConstants.h"
#include "Tests/CustomNavigationSpatialTestScene.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavReachabilityTestChecks::FCustomNavReachabilityTestChecks(FAutomationTestBase& InTest)
	: Test(InTest)
{
}

void FCustomNavReachabilityTestChecks::TestComplete(
	const FString& What, const FCustomNavReachabilityResult& Result, const uint64 Revision) const
{
	TestTruncated(What, Result, ECustomNavReachabilityTruncation::None, Revision);
}

void FCustomNavReachabilityTestChecks::TestTruncated(const FString& What, const FCustomNavReachabilityResult& Result,
	const ECustomNavReachabilityTruncation Expected, const uint64 Revision) const
{
	Test.TestEqual(FString::Printf(TEXT("%s: status"), *What), Result.Status, ECustomNavQueryStatus::Success);
	Test.TestTrue(FString::Printf(TEXT("%s: revision"), *What), Result.Revision == Revision);
	Test.TestEqual(FString::Printf(TEXT("%s: truncation"), *What), Result.Truncation, Expected);
	Test.TestTrue(FString::Printf(TEXT("%s: start polygon"), *What),
		Result.StartPolygon.IsSet() && Result.StartPolygon.Revision == Revision);
	Test.TestTrue(FString::Printf(TEXT("%s: the start comes first"), *What),
		Result.Polygons.Num() > 0 && Result.Polygons[0].Polygon == Result.StartPolygon);
}

void FCustomNavReachabilityTestChecks::TestPrefixOf(
	const FString& What, const FCustomNavReachabilityResult& Result, const FCustomNavReachabilityResult& Full) const
{
	const int32 Count = Result.Polygons.Num();
	if (!Test.TestTrue(
			FString::Printf(TEXT("%s: fewer polygons than the full search"), *What), Count < Full.Polygons.Num()))
	{
		return;
	}
	int32 NumOtherPolygon = 0;
	int32 NumOtherCost = 0;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FCustomNavReachablePolygon& Polygon = Result.Polygons[Index];
		const FCustomNavReachablePolygon& Final = Full.Polygons[Index];
		NumOtherPolygon += Polygon.Polygon == Final.Polygon ? 0 : 1;
		NumOtherCost += FMath::IsNearlyEqual(Final.Cost, Polygon.Cost, CostTolerance) ? 0 : 1;
	}
	Test.TestEqual(FString::Printf(TEXT("%s: the first polygons of the full search"), *What), NumOtherPolygon, 0);
	Test.TestEqual(FString::Printf(TEXT("%s: final costs"), *What), NumOtherCost, 0);
}

void FCustomNavReachabilityTestChecks::TestDearerBeyond(const FString& What, const FCustomNavReachabilityResult& Plain,
	const FCustomNavReachabilityResult& Weighted, const double MinX, const double MinExtraCost) const
{
	int32 NumCompared = 0;
	int32 NumCheap = 0;
	for (const FCustomNavReachablePolygon& Polygon : Plain.Polygons)
	{
		const FCustomNavReachablePolygon* const Dear = FindPolygon(Weighted, Polygon.Polygon);
		if (!IsBeyond(Polygon, MinX) || Dear == nullptr)
		{
			continue;
		}
		++NumCompared;
		NumCheap += Dear->Cost < Polygon.Cost + MinExtraCost ? 1 : 0;
	}
	Test.TestTrue(FString::Printf(TEXT("%s: polygons past the area compared"), *What), NumCompared > 0);
	Test.TestEqual(FString::Printf(TEXT("%s: dearer past the area"), *What), NumCheap, 0);
}

bool FCustomNavReachabilityTestChecks::HasPolygonOver(
	const FCustomNavReachabilityResult& Result, const FVector& Center, const FIntPoint& Coord)
{
	for (const FCustomNavReachablePolygon& Polygon : Result.Polygons)
	{
		if (FCustomNavSpatialTestScene::IsOverTile(Center, Coord, Polygon.Location))
		{
			return true;
		}
	}
	return false;
}

int32 FCustomNavReachabilityTestChecks::CountAbove(const FCustomNavReachabilityResult& Result, const double MinZ)
{
	int32 Count = 0;
	for (const FCustomNavReachablePolygon& Polygon : Result.Polygons)
	{
		Count += Polygon.Location.Z > MinZ ? 1 : 0;
	}
	return Count;
}

int32 FCustomNavReachabilityTestChecks::CountArea(const FCustomNavReachabilityResult& Result, const FAreaId Area)
{
	int32 Count = 0;
	for (const FCustomNavReachablePolygon& Polygon : Result.Polygons)
	{
		Count += Polygon.Area == Area ? 1 : 0;
	}
	return Count;
}

int32 FCustomNavReachabilityTestChecks::CountBeyond(const FCustomNavReachabilityResult& Result, const double MinX)
{
	int32 Count = 0;
	for (const FCustomNavReachablePolygon& Polygon : Result.Polygons)
	{
		Count += IsBeyond(Polygon, MinX) ? 1 : 0;
	}
	return Count;
}

bool FCustomNavReachabilityTestChecks::IsBeyond(const FCustomNavReachablePolygon& Polygon, const double MinX)
{
	return Polygon.Area == CustomNavigation::Area::Walkable && Polygon.Location.X > MinX;
}

const FCustomNavReachablePolygon* FCustomNavReachabilityTestChecks::FindPolygon(
	const FCustomNavReachabilityResult& Result, const FCustomNavPolygonRef& Polygon)
{
	for (const FCustomNavReachablePolygon& Candidate : Result.Polygons)
	{
		if (Candidate.Polygon == Polygon)
		{
			return &Candidate;
		}
	}
	return nullptr;
}

#endif
