// Created by Stalker7274

#include "Tests/CustomNavigationTileAsyncWaitCommand.h"
#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationTileAsyncState.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Data/Struct/CustomNavigationPathRequest.h"
#include "Data/Struct/CustomNavigationPathResult.h"
#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "HAL/PlatformTime.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavTileAsyncWaitCommand::FCustomNavTileAsyncWaitCommand(
	FAutomationTestBase& InTest, const TSharedRef<FCustomNavTileAsyncState>& InState)
	: Test(InTest)
	, State(InState)
{
}

bool FCustomNavTileAsyncWaitCommand::Update()
{
	const ECustomNavRegionState RegionState = State->Subsystem->GetRegionStatus(State->Key).State;
	const bool bIsDone = RegionState == ECustomNavRegionState::Ready || RegionState == ECustomNavRegionState::Failed;
	const bool bIsTimedOut = FPlatformTime::Seconds() - State->StartSeconds > TimeoutSeconds;
	if (!bIsDone && !bIsTimedOut)
	{
		return false;
	}
	Verify(bIsTimedOut);
	State->World.DestroyTestWorld(false);
	return true;
}

void FCustomNavTileAsyncWaitCommand::Verify(const bool bIsTimedOut) const
{
	const FCustomNavRegionStatus Status = State->Subsystem->GetRegionStatus(State->Key);
	Test.TestFalse(TEXT("Async tiles finished in time"), bIsTimedOut);
	Test.TestEqual(FString::Printf(TEXT("Async tiles outcome\n%s"), *Status.LastDiagnostics.ToString()),
		Status.LastOutcome, ECustomNavBuildStatus::Success);
	Test.TestEqual(TEXT("Async tiles revision"), Status.PublishedRevision, State->Revision);
	Test.TestEqual(TEXT("Async tiles: every tile baked once"), Status.TilesBaked, FCustomNavTileTestEnv::NumTiles);
	const FCustomNavRegionMeshPtr Mesh = State->Subsystem->GetPublishedRegion(State->Key);
	if (!Test.TestTrue(TEXT("Async tiles published"), Mesh.IsValid()))
	{
		return;
	}
	Test.TestEqual(TEXT("Async tiles: one entry per tile"), Mesh->Tiles.Num(), FCustomNavTileTestEnv::NumTiles);
	Test.TestEqual(TEXT("Async tiles: all rebuilt"), Mesh->NumRebuiltTiles(), FCustomNavTileTestEnv::NumTiles);
	TestRouteBothWays(TEXT("Async X seam"), FIntPoint(0, 0), FIntPoint(1, 0));
	TestRouteBothWays(TEXT("Async Y seam"), FIntPoint(0, 0), FIntPoint(0, 1));
}

void FCustomNavTileAsyncWaitCommand::TestRouteBothWays(
	const FString& What, const FIntPoint& From, const FIntPoint& To) const
{
	const FVector Start = FCustomNavTileTestEnv::GetTileCenter(State->Center, From);
	const FVector Goal = FCustomNavTileTestEnv::GetTileCenter(State->Center, To);
	TestRoute(FString::Printf(TEXT("%s, forward"), *What), Start, Goal);
	TestRoute(FString::Printf(TEXT("%s, backward"), *What), Goal, Start);
}

void FCustomNavTileAsyncWaitCommand::TestRoute(const FString& What, const FVector& Start, const FVector& Goal) const
{
	FCustomNavPathRequest Request;
	Request.Key = State->Key;
	Request.Start = Start;
	Request.Goal = Goal;
	const FCustomNavPathResult Result = State->Subsystem->FindPath(Request);
	FCustomNavPathTestChecks::TestCompleteRoute(Test, What, Result, Request);
	Test.TestEqual(*FString::Printf(TEXT("%s: revision"), *What), Result.Revision, State->Revision);
}

#endif
