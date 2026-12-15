#pragma once

#include "CoreMinimal.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

/** Runs a deadlock-sensitive test in a child editor so its blocked game thread cannot block the test runner. */
class FCustomNavRuntimeTestProcess final : public IAutomationLatentCommand
{
public:
	explicit FCustomNavRuntimeTestProcess(FAutomationTestBase& InTest);
	~FCustomNavRuntimeTestProcess() override;

	[[nodiscard]] static bool IsChild(const FAutomationTestBase& Test);
	[[nodiscard]] static bool Start(FAutomationTestBase& Test);
	[[nodiscard]] static bool FinishChild(const FAutomationTestBase& Test, bool bIsCompleted);

	bool Update() override final;

private:
	static constexpr double TimeoutSeconds = 180.0;
	static constexpr const TCHAR* PassedResult = TEXT("Passed");
	static constexpr const TCHAR* FailedResult = TEXT("Failed");

	[[nodiscard]] bool Launch();
	static void AppendPluginOverrides(FString& Arguments);
	[[nodiscard]] static FString GetModuleFingerprint();
	void StopProcess();

	FAutomationTestBase& Test;
	FProcHandle Process;
	FString LogPath;
	FString ResultPath;
	double Deadline = 0.0;
};

#endif
