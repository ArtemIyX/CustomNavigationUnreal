// Created by Stalker7274

#include "Tests/CustomNavigationTileAsyncState.h"
#include "Tests/CustomNavigationTileAsyncWaitCommand.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Navigation/CustomNavigationHardcodedProvider.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// The default worker and the engine ticker bake and publish every tile without help from the test
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTileAsyncWorkerTest, "CustomNavigation.Tiles.AsyncWorker", FCustomNavTileTestEnv::Flags)

bool FCustomNavTileAsyncWorkerTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FCustomNavTileAsyncState> State = MakeShared<FCustomNavTileAsyncState>();
	if (!State->World.CreateTestWorld(EWorldType::Game))
	{
		State->World.ForwardErrorMessages(this);
		return false;
	}
	State->Subsystem = UCustomNavigationWorldSubsystem::Get(State->World.GetTestWorld());
	if (!TestNotNull(TEXT("Subsystem"), State->Subsystem))
	{
		return false;
	}
	State->Key = FCustomNavRegionKey(TEXT("AsyncTiles"), TEXT("Default"));
	State->Center = FVector(-700.0, 500.0, 0.0);

	const TSharedRef<FCustomNavHardcodedGeometryProvider> Provider = MakeShared<FCustomNavHardcodedGeometryProvider>();
	Provider->AddPlane(State->Center, FVector2D(FCustomNavTileTestEnv::TileSize));
	State->Subsystem->RegisterGeometryProvider(Provider);

	FCustomNavRegionRequest Request;
	Request.Key = State->Key;
	Request.WorldBounds = FCustomNavTileTestEnv::MakeRegionBounds(State->Center);
	Request.Settings = FCustomNavTileTestEnv::MakeSettings(true);
	State->Revision = State->Subsystem->RequestRegionBuild(Request);
	if (!TestTrue(TEXT("Request accepted"), State->Revision > 0))
	{
		State->World.DestroyTestWorld(false);
		return false;
	}
	State->StartSeconds = FPlatformTime::Seconds();
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FCustomNavTileAsyncWaitCommand>(*this, State));
	return true;
}

#endif
