// Created by Stalker7274

#include "Tests/CustomNavigationTileSeamComparison.h"
#include "Tests/CustomNavigationPathTestChecks.h"
#include "Data/Struct/CustomNavigationPathResult.h"
#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavTileSeamComparison::FCustomNavTileSeamComparison(FAutomationTestBase& InTest, const FString& InName)
	: Test(InTest)
	, Name(InName)
	, Env(InTest)
{
}

bool FCustomNavTileSeamComparison::Init()
{
	return Env.Init();
}

const FCustomNavTileTestEnv& FCustomNavTileSeamComparison::GetEnv() const
{
	return Env;
}

bool FCustomNavTileSeamComparison::Build() const
{
	bool bIsBuilt = true;
	for (const bool bTiled : {false, true})
	{
		FCustomNavRegionRequest Request =
			FCustomNavTileTestEnv::MakeRegionRequest(MakeKey(bTiled), FVector::ZeroVector, bTiled);
		Request.Settings.AgentRadius = 0.f;
		Request.Settings.AgentMaxClimb = AgentMaxClimb;
		Request.Settings.bFilterLedgeSpans = false;
		bIsBuilt &= Env.BuildRegion(Request).IsValid();
	}
	return bIsBuilt;
}

void FCustomNavTileSeamComparison::TestStatus(
	const FVector& A, const FVector& B, const ECustomNavPathStatus Expected) const
{
	for (const bool bTiled : {false, true})
	{
		TestRouteStatus(bTiled, A, B, Expected);
		TestRouteStatus(bTiled, B, A, Expected);
	}
}

void FCustomNavTileSeamComparison::TestSeamCrossing(
	const FVector& A, const FVector& B, const FDoubleInterval& Range) const
{
	for (const bool bTiled : {false, true})
	{
		TestRouteCrossing(bTiled, A, B, Range);
		TestRouteCrossing(bTiled, B, A, Range);
	}
}

FCustomNavRegionKey FCustomNavTileSeamComparison::MakeKey(const bool bTiled)
{
	return FCustomNavRegionKey(bTiled ? TEXT("Tiled") : TEXT("Single"), TEXT("Default"));
}

FString FCustomNavTileSeamComparison::Describe(const bool bTiled, const FVector& Start, const FVector& Goal) const
{
	return FString::Printf(TEXT("%s, %s region, (%s) to (%s)"), *Name, bTiled ? TEXT("tiled") : TEXT("single"),
		*Start.ToCompactString(), *Goal.ToCompactString());
}

FCustomNavPathResult FCustomNavTileSeamComparison::FindPath(
	const bool bTiled, const FVector& Start, const FVector& Goal) const
{
	return Env.GetSubsystem().FindPath(FCustomNavPathTestEnv::MakePathRequest(MakeKey(bTiled), Start, Goal));
}

void FCustomNavTileSeamComparison::TestRouteStatus(
	const bool bTiled, const FVector& Start, const FVector& Goal, const ECustomNavPathStatus Expected) const
{
	const FCustomNavPathResult Result = FindPath(bTiled, Start, Goal);
	const FString StatusName =
		StaticEnum<ECustomNavPathStatus>()->GetNameStringByValue(static_cast<int64>(Result.Status));
	Test.TestEqual(*FString::Printf(TEXT("%s: status (got %s)"), *Describe(bTiled, Start, Goal), *StatusName),
		Result.Status, Expected);
}

void FCustomNavTileSeamComparison::TestRouteCrossing(
	const bool bTiled, const FVector& Start, const FVector& Goal, const FDoubleInterval& Range) const
{
	const FString What = Describe(bTiled, Start, Goal);
	const FCustomNavPathResult Result = FindPath(bTiled, Start, Goal);
	FCustomNavPathTestChecks::TestCompleteRoute(
		Test, What, Result, FCustomNavPathTestEnv::MakePathRequest(MakeKey(bTiled), Start, Goal));
	const TArray<double> Crossings = FindCrossings(Result.Waypoints);
	Test.TestTrue(*FString::Printf(TEXT("%s: crosses the seam"), *What), Crossings.Num() > 0);
	for (const double Crossing : Crossings)
	{
		Test.TestTrue(*FString::Printf(TEXT("%s: crosses at Y = %.1f, expected %.1f to %.1f"), *What, Crossing,
						  Range.Min, Range.Max),
			Range.Contains(Crossing));
	}
}

TArray<double> FCustomNavTileSeamComparison::FindCrossings(const TArray<FVector>& Waypoints)
{
	TArray<double> Crossings;
	for (int32 Index = 1; Index < Waypoints.Num(); ++Index)
	{
		const FVector& From = Waypoints[Index - 1];
		const FVector& To = Waypoints[Index];
		const bool bIsCrossing = (From.X < 0.0) != (To.X < 0.0);
		if (bIsCrossing)
		{
			Crossings.Add(FMath::Lerp(From.Y, To.Y, From.X / (From.X - To.X)));
		}
	}
	return Crossings;
}

#endif
