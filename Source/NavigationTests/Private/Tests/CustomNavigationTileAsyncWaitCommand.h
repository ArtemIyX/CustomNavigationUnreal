// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

struct FCustomNavTileAsyncState;

/**
 * Lets the engine tick until the tiled region of an async test is ready or failed, then checks the publication and
 * destroys the test world.
 */
class FCustomNavTileAsyncWaitCommand : public IAutomationLatentCommand
{
public:
	/** Four small tiles bake in well under a second; a build still running after this long is stuck [s]. */
	static constexpr double TimeoutSeconds = 30.0;

	FCustomNavTileAsyncWaitCommand(FAutomationTestBase& InTest, const TSharedRef<FCustomNavTileAsyncState>& InState);

	virtual bool Update() override;

private:
	void Verify(bool bIsTimedOut) const;
	void TestRouteBothWays(const FString& What, const FIntPoint& From, const FIntPoint& To) const;
	void TestRoute(const FString& What, const FVector& Start, const FVector& Goal) const;

	FAutomationTestBase& Test;
	TSharedRef<FCustomNavTileAsyncState> State;
};

#endif
